// Copyright (c) 2026 POK team
use spar_hir::{Classifier, Database, InstanceNode, TypedPropertyValue as V};
use std::{fs, path::Path};

fn callback(db: &Database, pkg: &str, name: &str) -> String {
    let Some(Classifier::Type(sub)) = db.find_classifier(&format!("{pkg}::{name}")) else {
        panic!("missing callback {pkg}::{name}")
    };
    let value = &sub
        .properties
        .iter()
        .find(|p| p.name.eq_ignore_ascii_case("source_name"))
        .unwrap()
        .value;
    super::ident(value.trim().trim_matches('"')).to_owned()
}

fn entry(node: &InstanceNode, key: &str) -> Option<String> {
    let (_, V::Classifier { type_name, .. }) = node
        .typed_properties
        .iter()
        .find(|(k, _)| k.eq_ignore_ascii_case(key))?
    else {
        panic!("expected classifier for {key}")
    };
    Some(type_name.clone())
}

fn compute(db: &Database, t: &InstanceNode) -> String {
    if let Some(name) = entry(t, "Compute_Entrypoint") {
        return callback(db, &t.package, &name);
    }
    for tree in db.item_trees() {
        for (_, i) in tree.component_impls.iter() {
            if i.type_name.as_str() != t.type_name
                || Some(i.impl_name.as_str()) != t.impl_name.as_deref()
            {
                continue;
            }
            let [seq] = i.call_sequences.as_slice() else {
                panic!("one sequence required")
            };
            let [call] = tree.call_sequences[*seq].calls.as_slice() else {
                panic!("one call required")
            };
            return callback(
                db,
                &t.package,
                tree.subprogram_calls[*call]
                    .called_subprogram
                    .as_ref()
                    .unwrap()
                    .type_name
                    .as_str(),
            );
        }
    }
    panic!("missing thread implementation")
}

pub fn generate(
    db: &Database,
    root: &InstanceNode,
    parts: &[&InstanceNode],
    out: &Path,
    mode: &str,
) {
    fs::create_dir(out).unwrap();
    let cpu = root
        .children
        .iter()
        .find(|n| n.category == spar_hir::ComponentCategory::Processor)
        .unwrap();
    let (schedule, sizes, alloc, count, major) = super::native::schedule(root, cpu, parts);
    let ipc = mode != "threads";
    let counts = if ipc { "3" } else { "2,2" };
    let sched = if ipc {
        "POK_SCHED_RR"
    } else {
        "POK_SCHED_RR,POK_SCHED_RR"
    };
    let locks = if ipc {
        "#define POK_NEEDS_LOCKOBJECTS 1\n#define POK_CONFIG_NB_LOCKOBJECTS 1\n#define POK_CONFIG_PARTITIONS_NLOCKOBJECTS {1}\n"
    } else {
        ""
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
#define POK_CONFIG_NB_PARTITIONS {}
#define POK_CONFIG_NB_THREADS {}
#define POK_CONFIG_PARTITIONS_NTHREADS {{{counts}}}
#define POK_CONFIG_PARTITIONS_SIZE {{{sizes}}}
#define POK_CONFIG_PARTITIONS_SCHEDULER {{{sched}}}
#define POK_CONFIG_SCHEDULING_SLOTS {{{schedule}}}
#define POK_CONFIG_SCHEDULING_SLOTS_ALLOCATION {{{alloc}}}
#define POK_CONFIG_SCHEDULING_NBSLOTS {count}
#define POK_CONFIG_SCHEDULING_MAJOR_FRAME {major}
#define POK_CONFIG_STACKS_SIZE 131072
{locks}",
            parts.len(),
            if ipc { 5 } else { 6 }
        ),
    )
    .unwrap();
    for p in parts {
        let n = p.children.len() + 1;
        let dir = out.join(super::ident(&p.name));
        fs::create_dir(&dir).unwrap();
        let mut resource = String::new();
        let mut create = "";
        let mut feature = "";
        let mut endpoint_defs = Vec::new();
        let mut role = Vec::new();
        if ipc {
            let [link] = p.connections.as_slice() else {
                panic!("one local route required")
            };
            let src = link.source.as_deref().unwrap().split('.').next().unwrap();
            let dst = link
                .destination
                .as_deref()
                .unwrap()
                .split('.')
                .next()
                .unwrap();
            for name in [src, dst] {
                role.push(p.children.iter().position(|t| t.name == name).unwrap());
            }
            assert_ne!(role[0], role[1]);
            match mode {
                "buffer" => {
                    feature = "#define POK_NEEDS_MIDDLEWARE 1\n#define POK_NEEDS_BUFFERS 1\n#define POK_CONFIG_NB_BUFFERS 1";
                    resource =
                        "char *pok_buffers_names[] = {\"ipc\"};\nstatic pok_buffer_id_t ipc;"
                            .into();
                    create = "check(pok_buffer_create(\"ipc\", 2 * sizeof(int), sizeof(int), POK_QUEUEING_DISCIPLINE_FIFO, &ipc));";
                }
                "blackboard" => {
                    feature = "#define POK_NEEDS_MIDDLEWARE 1\n#define POK_NEEDS_BLACKBOARDS 1\n#define POK_CONFIG_NB_BLACKBOARDS 1";
                    resource = "char *pok_blackboards_names[] = {\"ipc\"};\nstatic pok_blackboard_id_t ipc;".into();
                    create = "check(pok_blackboard_create(\"ipc\", sizeof(int), &ipc));";
                }
                "event" => {
                    feature = "#define POK_NEEDS_EVENTS 1";
                    resource = "static pok_event_id_t ipc;".into();
                    create = "check(pok_event_create(&ipc));";
                    // This is the smoke payload: emit one event to the AADL-selected receiver.
                    let _ = compute(db, &p.children[role[0]]);
                }
                _ => panic!("unsupported local IPC"),
            }
        }
        let mut jobs = String::new();
        let mut start = String::new();
        for (i, t) in p.children.iter().enumerate() {
            let callback = compute(db, t);
            let period = super::native::ns(
                &t.typed_properties
                    .iter()
                    .find(|(k, _)| k.eq_ignore_ascii_case("Period"))
                    .unwrap()
                    .1,
            );
            let sender = role.first() == Some(&i);
            let (decl, body) = match (mode, sender) {
                ("buffer", true) => (
                    format!("void {callback}(int *);"),
                    format!(
                        "int data; {callback}(&data); check(pok_buffer_send(ipc, &data, sizeof(data), 0));"
                    ),
                ),
                ("blackboard", true) => (
                    format!("void {callback}(int *);"),
                    format!(
                        "int data; {callback}(&data); check(pok_blackboard_display(ipc, &data, sizeof(data)));"
                    ),
                ),
                ("buffer" | "blackboard", false) => {
                    let read = if mode == "buffer" {
                        "pok_buffer_receive(ipc, 1000, &data, &len)"
                    } else {
                        "pok_blackboard_read(ipc, 0, &data, &len)"
                    };
                    (
                        format!("void {callback}(int);"),
                        format!(
                            "int data; pok_port_size_t len = 0; pok_ret_t r = {read}; if (r == POK_ERRNO_OK && len == sizeof(data)) {callback}(data); else if (r != POK_ERRNO_EMPTY && r != POK_ERRNO_TIMEOUT) check(r);"
                        ),
                    )
                }
                ("event", true) => (String::new(), "(void)pok_event_signal(ipc);".into()),
                ("event", false) => (
                    format!("void {callback}(void);"),
                    format!("if (pok_event_wait(ipc, 2000000) == POK_ERRNO_OK) {callback}();"),
                ),
                ("threads", _) => (format!("void {callback}(void);"), format!("{callback}();")),
                _ => unreachable!(),
            };
            endpoint_defs.push(decl);
            let init = entry(t, "Initialize_Entrypoint").map_or(String::new(), |s| {
                let name = self::callback(db, &t.package, &s);
                endpoint_defs.push(format!("void {name}(void);"));
                format!("{name}();")
            });
            jobs.push_str(&format!(
                "static void job{i}(void) {{ {init} for (;;) {{ {body} pok_thread_period(); }} }}\n"
            ));
            let stack = if ipc { 4096 } else { 30000 };
            start.push_str(&format!("check(pok_thread_attr_init(&attr)); attr.entry = job{i}; attr.period = {period}ULL; attr.deadline = attr.period; attr.stack_size = {stack}; attr.time_capacity = 1; check(pok_thread_create(&tid, &attr));\n"));
        }
        let declarations = endpoint_defs.join("\n");
        fs::write(
            dir.join("config.h"),
            format!(
                "#pragma once
#define POK_NEEDS_LIBC_STDIO 1
#define POK_NEEDS_LIBC_STRING 1
#define POK_NEEDS_LIBC_STDLIB 1
#define POK_NEEDS_THREADS 1
#define POK_NEEDS_PARTITIONS 1
#define POK_NEEDS_TIME 1
#define POK_NEEDS_SHUTDOWN 1
#define POK_CONFIG_NB_THREADS {n}
#define POK_CONFIG_STACKS_SIZE 64000
{feature}
"
            ),
        )
        .unwrap();
        fs::write(
            dir.join("main.c"),
            format!(
                "#include <core/event.h>
#include <core/thread.h>
#include <core/partition.h>
#include <core/shutdown.h>
#include <core/dependencies.h>
#include <core/lockobj.h>
#include <middleware/buffer.h>
#include <middleware/blackboard.h>
{resource}
{declarations}
static void check(pok_ret_t r) {{ if (r != POK_ERRNO_OK) pok_shutdown(); }}
{jobs}
int main(void) {{
  pok_thread_attr_t attr;
  uint32_t tid;
  {create}
  {start}
  pok_partition_set_mode(POK_PARTITION_MODE_NORMAL);
  return 0;
}}
"
            ),
        )
        .unwrap();
    }
}
