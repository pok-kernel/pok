// Copyright (c) 2026 POK team
// Native POK emission for a two-partition interpartition connection.
use spar_hir::{Classifier, Database, Direction, InstanceNode, TypedPropertyValue as Value};
use std::{fs, path::Path};

fn items(v: &Value) -> &[Value] {
    let Value::List { items } = v else {
        panic!("expected list")
    };
    items
}
fn reference(v: &Value) -> &str {
    let Value::Reference { path } = v else {
        panic!("expected reference")
    };
    path
}
fn quantity(v: &Value, units: &[(&str, u64)]) -> u64 {
    let Value::Integer { value, unit } = v else {
        panic!("expected integer")
    };
    let scale = units
        .iter()
        .find(|(u, _)| unit.as_deref().unwrap_or("").eq_ignore_ascii_case(u))
        .unwrap()
        .1;
    u64::try_from(*value).unwrap().checked_mul(scale).unwrap()
}
pub(super) fn ns(v: &Value) -> u64 {
    quantity(
        v,
        &[("ns", 1), ("us", 1000), ("ms", 1000000), ("s", 1000000000)],
    )
}

pub fn generate(
    db: &Database,
    root: &InstanceNode,
    parts: &[&InstanceNode],
    out: &Path,
    sampling: bool,
    recovery: bool,
    calls: &[(String, String, String)],
) {
    fs::create_dir(out).expect("output directory must be new");
    let cpu = root
        .children
        .iter()
        .find(|n| n.category == spar_hir::ComponentCategory::Processor)
        .unwrap();
    let (slots_csv, sizes, alloc, count, major) = schedule(root, cpu, parts);
    let [link] = root.connections.as_slice() else {
        panic!("expected one route")
    };
    let owner = |endpoint: &str| {
        parts
            .iter()
            .position(|p| endpoint.split('.').next() == Some(p.name.as_str()))
            .unwrap()
    };
    let sender = owner(link.source.as_deref().unwrap());
    let receiver = owner(link.destination.as_deref().unwrap());
    assert_ne!(sender, receiver);
    let names: Vec<_> = parts
        .iter()
        .map(|p| {
            let [f] = p.features.as_slice() else {
                panic!("expected one port")
            };
            format!("{}_{}", super::ident(&p.name), super::ident(&f.name))
        })
        .collect();
    let ipc = if sampling { "SAMPLING" } else { "QUEUEING" };
    let names_c = names
        .iter()
        .map(|n| format!("\"{n}\""))
        .collect::<Vec<_>>()
        .join(",");
    let names_max = names.iter().map(String::len).max().unwrap();
    let dest_counts = if sender == 0 { "1,0" } else { "0,1" };
    let destinations = if sender == 0 {
        "ports1,NULL"
    } else {
        "NULL,ports0"
    };
    let kernel_threads = if recovery { 8 } else { 6 };
    let thread_counts = if recovery { "3,3" } else { "2,2" };
    let error_config = if recovery {
        "#define POK_NEEDS_ERROR_HANDLING 1"
    } else {
        ""
    };
    let pkg = &parts[0].package;
    let data_name = &calls[0].1;
    assert!(calls.iter().all(|c| c.1.eq_ignore_ascii_case(data_name)));
    let typ = format!("{pkg}__{}", data_name.to_ascii_lowercase());
    let Some(Classifier::Type(data)) = db.find_classifier(&format!("{pkg}::{data_name}")) else {
        panic!("missing payload type")
    };
    let get = |name: &str| {
        data.properties
            .iter()
            .find(|p| p.name.eq_ignore_ascii_case(name))
            .unwrap()
    };
    let array = get("Data_Model::Data_Representation")
        .value
        .trim()
        .eq_ignore_ascii_case("Array");
    let (layout, payload_size) = if array {
        let base = get("Data_Model::Base_Type")
            .value
            .split(['(', ')'])
            .map(str::trim)
            .find(|s| s.contains("::"))
            .unwrap();
        let Some(Classifier::Type(byte)) = db.find_classifier(base) else {
            panic!("missing byte type")
        };
        for (name, value) in [
            ("Data_Model::Data_Representation", "Integer"),
            ("Data_Model::Number_Representation", "Unsigned"),
            ("Source_Data_Size", "1 Bytes"),
        ] {
            assert!(
                byte.properties
                    .iter()
                    .any(|p| p.name.eq_ignore_ascii_case(name)
                        && p.value.trim().eq_ignore_ascii_case(value))
            );
        }
        let len = get("Data_Model::Dimension")
            .value
            .trim_matches(['(', ')'])
            .trim()
            .parse::<usize>()
            .unwrap();
        (format!("typedef uint8_t {typ}[{len}];"), len.to_string())
    } else {
        assert!(
            get("Data_Model::Data_Representation")
                .value
                .trim()
                .eq_ignore_ascii_case("Integer")
        );
        (format!("typedef int {typ};"), "sizeof(int)".to_string())
    };
    let sampling_config = if sampling {
        let entries = (0..parts.len())
            .map(|i| {
                let direction = if i == sender { "OUT" } else { "IN" };
                format!("{{{payload_size},POK_PORT_DIRECTION_{direction}}}")
            })
            .collect::<Vec<_>>()
            .join(",");
        format!("#define POK_CONFIG_APEX_SAMPLING_PORTS {{{entries}}}\n")
    } else {
        String::new()
    };
    fs::write(
        out.join("kernel.h"),
        format!(
            "#pragma once
#include <core/schedvalues.h>
#define POK_NEEDS_THREADS 1
#define POK_NEEDS_PARTITIONS 1
#define POK_NEEDS_SCHED 1
#define POK_NEEDS_SCHED_RR 1
#define POK_NEEDS_GETTICK 1
#define POK_NEEDS_PORTS_{ipc} 1
#define POK_CONFIG_NB_PARTITIONS 2
#define POK_CONFIG_NB_THREADS {kernel_threads}
{error_config}
#define POK_CONFIG_PARTITIONS_NTHREADS {{{thread_counts}}}
#define POK_CONFIG_PARTITIONS_SIZE {{{sizes}}}
#define POK_CONFIG_PARTITIONS_SCHEDULER {{POK_SCHED_RR,POK_SCHED_RR}}
#define POK_CONFIG_SCHEDULING_SLOTS {{{slots_csv}}}
#define POK_CONFIG_SCHEDULING_SLOTS_ALLOCATION {{{alloc}}}
#define POK_CONFIG_SCHEDULING_NBSLOTS {count}
#define POK_CONFIG_SCHEDULING_MAJOR_FRAME {major}
#define POK_CONFIG_STACKS_SIZE 32768
#define POK_CONFIG_PARTITIONS_PORTS {{0,1}}
#define POK_CONFIG_NB_PORTS 2
#define POK_CONFIG_NB_GLOBAL_PORTS 2
{sampling_config}"
        ),
    )
    .unwrap();
    fs::write(
        out.join("routing.c"),
        format!(
            "#include <types.h>
#include <middleware/port.h>
static uint8_t ports0[] = {{0}};
static uint8_t ports1[] = {{1}};
uint8_t pok_ports_nb_ports_by_partition[] = {{1,1}};
uint8_t *pok_ports_by_partition[] = {{ports0,ports1}};
char *pok_ports_names[] = {{{names_c}}};
uint32_t pok_ports_names_max_len = {names_max};
uint8_t pok_ports_identifiers[] = {{0,1}};
uint8_t pok_ports_nb_destinations[] = {{{dest_counts}}};
uint8_t *pok_ports_destinations[] = {{{destinations}}};
uint8_t pok_ports_kind[] = {{POK_PORT_KIND_{ipc},POK_PORT_KIND_{ipc}}};
uint8_t pok_ports_nodes[] = {{0,0}};
uint8_t pok_global_ports_to_local_ports[] = {{0,1}};
uint8_t pok_local_ports_to_global_ports[] = {{0,1}};
"
        ),
    )
    .unwrap();
    for (i, p) in parts.iter().enumerate() {
        let dir = out.join(super::ident(&p.name));
        fs::create_dir(&dir).unwrap();
        let sending = i == sender;
        let (symbol, _, wrapper) = &calls[i];
        fs::write(dir.join("subprograms.c"), wrapper).unwrap();
        assert_eq!(
            p.features[0].direction,
            Some(if sending {
                Direction::Out
            } else {
                Direction::In
            })
        );
        let [thread] = p.children.as_slice() else {
            panic!("thread")
        };
        let period = ns(&thread
            .typed_properties
            .iter()
            .find(|(k, _)| k.eq_ignore_ascii_case("Period"))
            .unwrap()
            .1);
        let port_name = &names[i];
        let queue = p.features[0]
            .typed_properties
            .iter()
            .find(|(k, _)| k.eq_ignore_ascii_case("Queue_Size"))
            .map_or(1, |(_, v)| quantity(v, &[("", 1)]));
        let data = if array { "data" } else { "&data" };
        let direction = if sending { "OUT" } else { "IN" };
        let create = if sampling {
            let refresh = ns(&p.features[0].typed_properties["ARINC653::Sampling_Refresh_Period"]);
            format!(
                "pok_port_sampling_create(\"{port_name}\", sizeof({typ}), POK_PORT_DIRECTION_{direction}, {refresh}ULL, &port)"
            )
        } else {
            format!(
                "pok_port_queueing_create(\"{port_name}\", {queue} * sizeof({typ}), POK_PORT_DIRECTION_{direction}, POK_QUEUEING_DISCIPLINE_FIFO, &port)"
            )
        };
        let activity = match (sending, sampling) {
            (true, true) => format!(
                "{symbol}(&data); ASSERT_RET(pok_port_sampling_write(port, {data}, sizeof(data)));"
            ),
            (true, false) => {
                let timeout = thread.features[0]
                    .typed_properties
                    .iter()
                    .find(|(k, _)| {
                        k.eq_ignore_ascii_case("Compute_Deadline")
                            || k.eq_ignore_ascii_case("ARINC653::Timeout")
                    })
                    .map_or(0, |(_, v)| ns(v));
                format!(
                    "{symbol}(&data); ASSERT_RET(pok_port_queueing_send(port, {data}, sizeof(data), {timeout}ULL));"
                )
            }
            (false, true) => format!(
                "pok_port_size_t length = 0; bool_t valid = 0; pok_ret_t ret = pok_port_sampling_read(port, {data}, &length, &valid); if (ret == POK_ERRNO_OK && valid && length == sizeof(data)) {symbol}(data);"
            ),
            (false, false) => format!(
                "for (;;) {{ pok_port_size_t length = 0; pok_ret_t ret = pok_port_queueing_receive(port, 0, sizeof(data), {data}, &length); if (ret == POK_ERRNO_EMPTY || ret == POK_ERRNO_TIMEOUT) break; ASSERT_RET(ret); if (length == sizeof(data)) {symbol}(data); }}"
            ),
        };
        fs::write(
            dir.join("gtypes.h"),
            format!("#pragma once\n#include <types.h>\n{layout}\n"),
        )
        .unwrap();
        let pointer = if sending { " *" } else { "" };
        fs::write(
            dir.join("subprograms.h"),
            format!("#pragma once\n#include \"gtypes.h\"\nvoid {symbol}({typ}{pointer});\n"),
        )
        .unwrap();
        let mut handler = "";
        let mut register = "";
        let partition_threads = if recovery { 3 } else { 2 };
        let mut partition_error = String::new();
        if recovery && !sending {
            let properties = &thread.properties;
            let errors: Vec<_> = properties["POK::Recovery_Errors"]
                .trim_matches(['(', ')'])
                .split(',')
                .map(str::trim)
                .collect();
            let actions: Vec<_> = properties["POK::Recovery_Actions"]
                .trim_matches(['(', ')'])
                .split(',')
                .map(str::trim)
                .collect();
            assert_eq!(errors.len(), actions.len());
            assert!(
                errors
                    .iter()
                    .zip(actions)
                    .any(|(e, a)| e.eq_ignore_ascii_case("Numeric_Error")
                        && a.eq_ignore_ascii_case("Partition_Restart"))
            );
            partition_error =
                "#define POK_NEEDS_ERROR_HANDLING 1\n#define POK_USE_GENERATED_ERROR_HANDLER 1"
                    .into();
            handler = "#include <core/error.h>\nvoid pok_error_handler_worker(void) { for (;;) { pok_error_status_t status; pok_thread_stop_self(); ASSERT_RET(pok_error_get(&status)); if (status.error_kind != POK_ERROR_KIND_NUMERIC_ERROR) pok_shutdown(); ASSERT_RET(pok_partition_set_mode(POK_PARTITION_MODE_INIT_WARM)); } }";
            register = "ASSERT_RET(pok_error_handler_create());";
        }
        fs::write(dir.join("config.h"), format!("#pragma once\n#define POK_NEEDS_LIBC_STDIO 1\n#define POK_NEEDS_LIBC_STRING 1\n#define POK_NEEDS_THREADS 1\n#define POK_NEEDS_PARTITIONS 1\n#define POK_NEEDS_TIME 1\n#define POK_NEEDS_PORTS_{ipc} 1\n#define POK_NEEDS_SHUTDOWN 1\n#define POK_CONFIG_NB_THREADS {partition_threads}\n{partition_error}\n#define POK_CONFIG_STACKS_SIZE 16384\n")).unwrap();
        fs::write(
            dir.join("main.c"),
            format!(
                "#include \"subprograms.h\"
#include <assert.h>
#include <core/thread.h>
#include <core/partition.h>
#include <middleware/port.h>
#include <errno.h>
#include <core/shutdown.h>
#define ASSERT_RET(expr) do {{ if ((expr) != POK_ERRNO_OK) pok_shutdown(); }} while (0)
{handler}
static pok_port_id_t port;
static void job(void) {{
  for (;;) {{
    {typ} data;
{activity}
    pok_thread_period();
  }}
}}
int main(void) {{
  pok_thread_attr_t attr;
  uint32_t thread;
  ASSERT_RET({create});
  ASSERT_RET(pok_thread_attr_init(&attr));
  attr.entry = job;
  attr.period = {period}ULL;
  attr.deadline = attr.period;
  attr.stack_size = 4096;
  ASSERT_RET(pok_thread_create(&thread, &attr));
  {register}
  pok_partition_set_mode(POK_PARTITION_MODE_NORMAL);
  return 0;
}}
"
            ),
        )
        .unwrap();
    }
}

pub(super) fn schedule(
    root: &InstanceNode,
    cpu: &InstanceNode,
    parts: &[&InstanceNode],
) -> (String, String, String, usize, u64) {
    assert!(cpu.properties["POK::Architecture"].eq_ignore_ascii_case("x86"));
    assert!(cpu.properties["POK::BSP"].eq_ignore_ascii_case("x86_qemu"));
    let (slots, sizes, allocation, major) = schedule_values(root, cpu, parts);
    let csv = |v: &[u64]| v.iter().map(u64::to_string).collect::<Vec<_>>().join(",");
    let slots_csv = csv(&slots);
    let sizes = csv(&sizes);
    let alloc = csv(&allocation.iter().map(|&i| i as u64).collect::<Vec<_>>());
    let count = slots.len();
    (slots_csv, sizes, alloc, count, major)
}

pub(super) fn schedule_values(
    root: &InstanceNode,
    cpu: &InstanceNode,
    parts: &[&InstanceNode],
) -> (Vec<u64>, Vec<u64>, Vec<usize>, u64) {
    let props = &cpu.typed_properties;
    let slots: Vec<_> = items(&props["POK::Slots"]).iter().map(ns).collect();
    let major = ns(props
        .get("POK::Major_Frame")
        .or_else(|| props.get("ARINC653::Module_Major_Frame"))
        .unwrap());
    assert_eq!(slots.iter().sum::<u64>(), major);
    let allocation: Vec<_> = items(&props["POK::Slots_Allocation"])
        .iter()
        .map(|r| {
            let binding = format!("{}.{}", cpu.name, reference(r));
            parts
                .iter()
                .position(|p| {
                    reference(
                        &items(
                            &p.typed_properties
                                .iter()
                                .find(|(k, _)| k.eq_ignore_ascii_case("actual_processor_binding"))
                                .unwrap()
                                .1,
                        )[0],
                    ) == binding
                })
                .unwrap()
        })
        .collect();
    assert_eq!(slots.len(), allocation.len());
    let size_units = &[("", 1), ("byte", 1), ("bytes", 1), ("kbyte", 1000)];
    let sizes: Vec<_> = parts
        .iter()
        .map(|p| {
            if let Some(size) = p.typed_properties.get("POK::Needed_Memory_Size") {
                quantity(size, size_units)
            } else {
                let binding = reference(
                    &items(
                        &p.typed_properties
                            .iter()
                            .find(|(k, _)| k.eq_ignore_ascii_case("actual_memory_binding"))
                            .unwrap()
                            .1,
                    )[0],
                );
                let [parent, child] = binding.split('.').collect::<Vec<_>>().try_into().unwrap();
                let memory = root
                    .children
                    .iter()
                    .find(|n| n.name == parent)
                    .unwrap()
                    .children
                    .iter()
                    .find(|n| n.name == child)
                    .unwrap();
                quantity(
                    &memory
                        .typed_properties
                        .iter()
                        .find(|(k, _)| {
                            k.eq_ignore_ascii_case("memory_size")
                                || k.eq_ignore_ascii_case("byte_count")
                        })
                        .unwrap()
                        .1,
                    size_units,
                )
            }
        })
        .collect();
    (slots, sizes, allocation, major)
}
