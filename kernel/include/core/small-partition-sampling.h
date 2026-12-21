/*
 *                               POK header
 *
 * The following file is a part of the POK project. Any modification should
 * be made according to the POK licence. You CANNOT use this file or a part
 * of a file for your own project.
 *
 * For more information on the POK licence, please see our LICENCE FILE
 *
 * Please follow the coding guidelines described in doc/CODING_GUIDELINES
 *
 *                                      Copyright (c) 2026 POK team
 */

#ifndef POK_SMALL_PARTITION_SAMPLING_H
#define POK_SMALL_PARTITION_SAMPLING_H

#ifdef POK_CONFIG_ARM_SAMPLING_CHANNELS
#include "../../../libpok/include/arinc653/arm-sampling.h"
#include <middleware/sampling.h>

static const struct {
  uint32_t owner[2];
  const char *name[2];
  uint32_t capacity, refresh_us; /* Legacy deployment metadata. */
} sampling_channels[] = POK_CONFIG_ARM_SAMPLING_CHANNELS;

static struct {
  pok_sample_t sample;
  uint64_t refresh[2];
  bool_t open[2];
  bool_t last_read_valid;
  uint8_t bytes[POK_CONFIG_ARM_SAMPLING_MAX_SIZE];
} samples[sizeof(sampling_channels) / sizeof(sampling_channels[0])];

static bool_t sample_writable(uint32_t base, uint32_t addr, uint32_t size) {
  return contains(base + REGION_SIZE, REGION_SIZE, addr, size);
}

static uint32_t sampling_call(uint32_t base, uint32_t owner, uint32_t op,
                              uint32_t addr) {
  enum { OK, NO_SAMPLE, INVALID_PARAM = 3, INVALID_CONFIG, INVALID_MODE };
  struct arm_sampling_request req;
  const unsigned channels = sizeof(samples) / sizeof(samples[0]);
  if (!contains(base, SLOT_SIZE, addr, sizeof(req)))
    return INVALID_PARAM;
  memcpy(&req, (void *)addr, sizeof(req));
  if (op == SAMPLING_CREATE &&
      pok_partitions[owner].mode == POK_PARTITION_MODE_NORMAL)
    return INVALID_MODE;

  unsigned index, end;
#if defined(POK_ARM_LAB) && defined(POK_CONFIG_ARM_LAB_MODE_OWNER)
  static bool_t mode_open;
  const bool_t lookup = op == SAMPLING_CREATE || op == SAMPLING_ID;
  const unsigned mode_id = 2 * channels + 1;
  if (owner == POK_CONFIG_ARM_LAB_MODE_OWNER &&
      (lookup ? lab_port_name(base, req.address, POK_CONFIG_ARM_LAB_MODE_NAME)
              : req.id == mode_id)) {
    if (lookup) {
      if ((req.id & 3) || !sample_writable(base, req.id, 4))
        return INVALID_PARAM;
      if (op == SAMPLING_CREATE &&
          (req.length != 1 || req.direction || req.refresh != 250000000ull))
        return INVALID_CONFIG;
      if (op == SAMPLING_ID && !mode_open)
        return INVALID_CONFIG;
      *(uint32_t *)req.id = mode_id;
      if (op == SAMPLING_CREATE && mode_open)
        return NO_SAMPLE;
      mode_open = TRUE;
      return OK;
    }
    if (op != SAMPLING_WRITE || !mode_open)
      return INVALID_MODE;
    if (req.length != 1 || !contains(base, SLOT_SIZE, req.address, 1))
      return INVALID_PARAM;
    const unsigned mode = *(const uint8_t *)req.address;
    if ((mode >> 1) > LAB_WAVE_PHASE_MASK)
      return INVALID_PARAM;
    pok_lab_link(mode & 1, mode >> 1);
    return OK;
  }
#endif
  if (op == SAMPLING_CREATE || op == SAMPLING_ID) {
    for (index = 0; index < channels; ++index) {
      end = sampling_channels[index].owner[0] == owner ? 0 : 1;
      if (sampling_channels[index].owner[end] != owner)
        continue;
      const char *name = sampling_channels[index].name[end];
      unsigned i = 0;
      for (;; ++i) {
        if (!contains(base, SLOT_SIZE, req.address, i + 1))
          return INVALID_PARAM;
        if (((const char *)req.address)[i] != name[i])
          break;
        if (!name[i])
          goto found;
      }
    }
    return INVALID_CONFIG;
  found:
    if ((req.id & 3) || !sample_writable(base, req.id, 4))
      return INVALID_PARAM;
    if (op == SAMPLING_CREATE &&
        (!req.refresh || req.refresh > (uint64_t)0x7fffffffffffffff ||
         req.length != sampling_channels[index].capacity ||
         req.direction != end))
      return INVALID_CONFIG;
    const bool_t existed = samples[index].open[end];
    if (op == SAMPLING_ID && !existed)
      return INVALID_CONFIG;
    *(uint32_t *)req.id = 2 * index + end + 1;
    if (op == SAMPLING_CREATE && !existed) {
      samples[index].refresh[end] = req.refresh;
      samples[index].open[end] = TRUE;
    }
    return existed && op == SAMPLING_CREATE ? NO_SAMPLE : OK;
  }
  if (!req.id || req.id > 2 * channels)
    return INVALID_PARAM;
  index = (req.id - 1) / 2;
  end = (req.id - 1) % 2;
  if (sampling_channels[index].owner[end] != owner)
    return INVALID_PARAM;
  if (!samples[index].open[end])
    return INVALID_PARAM;

  const bool_t source = end == 0;
  const uint32_t capacity = sampling_channels[index].capacity;
  const uint64_t refresh = samples[index].refresh[end];
  const uint64_t now = POK_GETTICK();
  const bool_t present = samples[index].sample.length != 0;
  const bool_t valid = pok_sample_is_fresh(
      present, samples[index].sample.timestamp, refresh, now);
  switch (op) {
  case SAMPLING_WRITE:
    if (!source)
      return INVALID_MODE;
    if (!req.length)
      return INVALID_PARAM;
    if (req.length > capacity)
      return INVALID_CONFIG;
    if (!contains(base, SLOT_SIZE, req.address, req.length))
      return INVALID_PARAM;
    /* Before creation the destination has no sample storage association. */
    if (!samples[index].open[1])
      return OK;
    return pok_sample_publish(&samples[index].sample, samples[index].bytes,
                              capacity, (const void *)req.address, req.length,
                              now) == POK_ERRNO_OK
               ? OK
               : INVALID_PARAM;
  case SAMPLING_READ: {
    if (source)
      return INVALID_MODE;
    if (((req.length | req.validity) & 3) || req.length == req.validity ||
        !sample_writable(base, req.length, 4) ||
        !sample_writable(base, req.validity, 4) ||
        !sample_writable(base, req.address, capacity) ||
        (req.length < req.address + capacity && req.address < req.length + 4) ||
        (req.validity < req.address + capacity &&
         req.address < req.validity + 4))
      return INVALID_PARAM;
    const pok_ret_t ret =
        pok_sample_copy(&samples[index].sample, present, samples[index].bytes,
                        (void *)req.address, samples[index].sample.length);
    samples[index].last_read_valid = valid;
    *(uint32_t *)req.length = samples[index].sample.length;
    *(uint32_t *)req.validity = valid;
    return ret == POK_ERRNO_OK ? OK : NO_SAMPLE;
  }
  case SAMPLING_STATUS: {
    struct arm_sampling_status out = {
        refresh, capacity, end, !source && samples[index].last_read_valid, 0};
    if (!sample_writable(base, req.address, sizeof(out)))
      return INVALID_PARAM;
    memcpy((void *)req.address, &out, sizeof(out));
    return OK;
  }
  default:
    return INVALID_PARAM;
  }
}
#endif

#endif
