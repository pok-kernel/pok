// Copyright (c) 2026 POK team
// Lower the single-thread STM32 deployment to the Meson manifest.
use crate::{ident, native::schedule_values};
use spar_hir::{
    ComponentCategory, ConnectionKind, Direction, FeatureKind, InstanceNode,
    TypedPropertyValue as Value,
};
use std::{fmt::Write, fs, path::Path};

fn time_ns(value: &Value) -> i64 {
    let Value::Integer { value, unit } = value else {
        panic!("expected integer duration")
    };
    let scale = match unit.as_deref() {
        Some("ns") => 1,
        Some("us") => 1_000,
        Some("ms") => 1_000_000,
        Some("sec") => 1_000_000_000,
        _ => panic!("expected ns, us, ms or sec"),
    };
    value.checked_mul(scale).expect("duration overflow")
}

pub(super) fn generate(root: &InstanceNode, parts: &[&InstanceNode], out: &Path) {
    let cpus: Vec<_> = root
        .children
        .iter()
        .filter(|n| n.category == ComponentCategory::Processor)
        .collect();
    let [cpu] = cpus.as_slice() else {
        panic!("STM32 deployment requires one processor");
    };
    assert!(
        (1..=3).contains(&parts.len()),
        "STM32 supports one to three partitions"
    );
    let (slots, sizes, allocation, major) = schedule_values(root, cpu, parts);
    assert!(!slots.is_empty() && slots.iter().all(|n| *n > 0 && n % 1_000_000 == 0));
    let mut yaml = String::from("target:\n  arch: arm\n  bsp: b-l475e-iot01a\npartitions:\n");
    let mut fifo = None;
    let mut sampling = Vec::new();
    let mut devices = std::collections::BTreeMap::new();
    let mut connected = std::collections::BTreeSet::new();
    for link in &root.connections {
        assert_eq!(link.kind, ConnectionKind::Port);
        assert!(!link.is_bidirectional);
        let mut endpoint = |path: &str, direction| {
            let (owner, feature) = path.split_once('.').expect("process.port");
            let p = root
                .children
                .iter()
                .find(|p| p.name == owner)
                .expect("port owner");
            assert!(matches!(
                p.category,
                ComponentCategory::Process | ComponentCategory::Device
            ));
            let f = p
                .features
                .iter()
                .find(|f| f.name == feature)
                .expect("port feature");
            assert_eq!(f.direction, Some(direction));
            assert!(connected.insert(path.to_owned()), "port connected twice");
            (
                ident(owner).to_owned(),
                ident(feature).to_owned(),
                f.kind,
                p.category == ComponentCategory::Device,
            )
        };
        let (src, tx, kind, src_device) = endpoint(link.source.as_deref().unwrap(), Direction::Out);
        let (dst, rx, other_kind, dst_device) =
            endpoint(link.destination.as_deref().unwrap(), Direction::In);
        assert_ne!(src, dst);
        assert_eq!(kind, other_kind);
        let integer = |key: &str, units: Option<&str>| {
            let Value::Integer { value, unit } = &link.typed_properties[key] else {
                panic!("invalid {key}");
            };
            assert_eq!(unit.as_deref(), units);
            *value
        };
        if src_device || dst_device {
            assert_ne!(src_device, dst_device);
            let (key, partition, port) =
                match (src.as_str(), tx.as_str(), dst.as_str(), rx.as_str(), kind) {
                    ("usart1", "events_out", _, _, FeatureKind::EventDataPort) if src_device => {
                        assert_eq!(integer("POK::FIFO_Message_Size", Some("Byte")), 64);
                        assert_eq!(integer("POK::FIFO_Depth", None), 1);
                        ("uart", dst, rx)
                    }
                    (_, _, "dm163", "pixels_in", FeatureKind::EventDataPort) if dst_device => {
                        assert_eq!(integer("POK::FIFO_Message_Size", Some("Byte")), 128);
                        assert_eq!(integer("POK::FIFO_Depth", None), 1);
                        ("pixels", src, tx)
                    }
                    (_, _, "dm163", "mode_in", FeatureKind::DataPort) if dst_device => {
                        assert_eq!(integer("POK::Sampling_Message_Size", Some("Byte")), 1);
                        assert_eq!(
                            time_ns(&link.typed_properties["POK::Sampling_Refresh_Period"]),
                            250_000_000
                        );
                        ("mode", src, tx)
                    }
                    _ => panic!("unsupported STM32 board device connection"),
                };
            assert!(devices.insert(key, (partition, port)).is_none());
            continue;
        }
        match kind {
            FeatureKind::EventDataPort => {
                let size = integer("POK::FIFO_Message_Size", Some("Byte"));
                let depth = integer("POK::FIFO_Depth", None);
                assert!(
                    (1..=256).contains(&size) && (1..=128).contains(&depth) && size * depth <= 4096
                );
                assert!(fifo.replace((src, tx, dst, rx, size, depth)).is_none());
            }
            FeatureKind::DataPort => {
                let size = integer("POK::Sampling_Message_Size", Some("Byte"));
                let ns = time_ns(&link.typed_properties["POK::Sampling_Refresh_Period"]);
                assert_eq!(
                    ns % 1_000,
                    0,
                    "sampling freshness requires whole microseconds"
                );
                let refresh = ns / 1_000;
                assert!((1..=256).contains(&size) && (1..=i64::from(u32::MAX)).contains(&refresh));
                sampling.push((src, tx, dst, rx, size, refresh));
                assert!(sampling.len() <= 2, "at most two STM32 sampling channels");
            }
            _ => panic!("unsupported STM32 port kind"),
        }
    }
    for (p, size) in parts.iter().zip(sizes) {
        let [thread] = p.children.as_slice() else {
            panic!("STM32 partitions require one thread");
        };
        assert_eq!(thread.category, ComponentCategory::Thread);
        assert!(
            p.features
                .iter()
                .all(|f| connected.contains(&format!("{}.{}", p.name, f.name)))
        );
        assert!(thread.features.is_empty());
        assert_eq!(size, 32768);
        let Value::List { items } = &p.typed_properties["POK::Additional_Features"] else {
            panic!("expected POK features");
        };
        let mut features = Vec::new();
        for feature in items {
            let Value::Enum { value } = feature else {
                panic!("expected POK feature name");
            };
            let name = match value.to_ascii_lowercase().as_str() {
                "console" => "console",
                "libc_stdio" | "libc_stdlib" => "libc",
                "timer" => "timer",
                "arinc653_time" => "arinc653_time",
                "arinc653_partition" => "arinc653_partition",
                "shutdown" => "shutdown",
                _ => panic!("unsupported STM32 feature: {value}"),
            };
            if !features.contains(&name) {
                features.push(name);
            }
        }
        if fifo.is_some() {
            features.push("arm_fifo");
        }
        if !sampling.is_empty() {
            features.push("arm_sampling");
        }
        let source = &p
            .typed_properties
            .iter()
            .find(|(k, _)| k.eq_ignore_ascii_case("source_text"))
            .expect("partition Source_Text")
            .1;
        let Value::List { items } = source else {
            panic!("expected Source_Text list");
        };
        let [Value::String { value }] = items.as_slice() else {
            panic!("expected one payload source");
        };
        let name = ident(&p.name);
        let (stem, extension) = value.rsplit_once('.').expect("payload extension");
        let stem = ident(stem);
        let payload = match extension {
            "c" => format!("objects: [{stem}.o]"),
            "adb" => format!("sources: [{stem}.adb]"),
            _ => panic!("expected C or Ada payload"),
        };
        writeln!(yaml, "  - name: {name}\n    size: {size}\n    features: [{}]\n    threads: {{count: 1, features: []}}\n    {payload}", features.join(", ")).unwrap();
    }
    writeln!(
        yaml,
        "kernel:\n  features: [assert]\n  scheduler:\n    major_frame: {major}ns\n    slots:"
    )
    .unwrap();
    for (duration, partition) in slots.into_iter().zip(allocation) {
        writeln!(
            yaml,
            "      - {{partition: {}, duration: {duration}ns}}",
            parts[partition].name
        )
        .unwrap();
    }
    if let Some((src, tx, dst, rx, size, depth)) = fifo {
        writeln!(yaml, "arm_fifo:\n  source: {src}\n  destination: {dst}\n  source_name: {tx}\n  destination_name: {rx}\n  size: {size}\n  depth: {depth}").unwrap();
    }
    if !sampling.is_empty() {
        writeln!(yaml, "arm_sampling:").unwrap();
    }
    for (src, tx, dst, rx, size, refresh) in sampling {
        writeln!(yaml, "  - source: {src}\n    destination: {dst}\n    source_name: {tx}\n    destination_name: {rx}\n    size: {size}\n    refresh_us: {refresh}").unwrap();
    }
    if !devices.is_empty() {
        assert_eq!(
            devices.len(),
            3,
            "expected all three STM32 matrix device endpoints"
        );
        writeln!(yaml, "stm32_lab_devices:").unwrap();
        for (key, (partition, port)) in devices {
            writeln!(yaml, "  {key}: {{partition: {partition}, port: {port}}}").unwrap();
        }
    }
    if let Some(period) = cpu.typed_properties.get("POK::STM32_TIM2_Period") {
        let ns = time_ns(period);
        assert!((500..=i64::from(u32::MAX)).contains(&ns) && ns % 500 == 0);
        writeln!(yaml, "stm32_tim2_period_ns: {ns}").unwrap();
    }
    fs::create_dir(out).unwrap();
    fs::write(out.join("config.yaml"), yaml).unwrap();
}
