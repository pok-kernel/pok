// Copyright (c) 2026 POK team
// Resolve the requested AADL root and emit a POK deployment.

mod arm;
mod local;
mod native;
use spar_hir::{Classifier, ConnectionKind, Database, Direction, FeatureKind, InstanceNode};
use std::{env, fs, path::Path};

fn ident(s: &str) -> &str {
    assert!(
        !s.is_empty()
            && s.bytes().enumerate().all(|(i, b)| {
                b.is_ascii_alphabetic() || b == b'_' || (i > 0 && b.is_ascii_digit())
            }),
        "not a C identifier: {s}"
    );
    s
}

fn wrappers(db: &Database, partition: &InstanceNode) -> (String, String, String) {
    let [thread] = partition.children.as_slice() else {
        panic!("expected one thread")
    };
    let implementation = thread.impl_name.as_deref().expect("thread implementation");
    let mut matches = db
        .item_trees()
        .iter()
        .flat_map(|t| t.component_impls.iter().map(move |(_, i)| (t, i)))
        .filter(|(_, i)| {
            i.type_name.as_str() == thread.type_name && i.impl_name.as_str() == implementation
        });
    let (tree, item) = matches.next().expect("thread item");
    assert!(matches.next().is_none(), "ambiguous thread implementation");
    let [sequence] = item.call_sequences.as_slice() else {
        panic!("expected one sequence")
    };
    let [call] = tree.call_sequences[*sequence].calls.as_slice() else {
        panic!("expected one call")
    };
    assert!(tree.call_sequences[*sequence].in_modes.is_empty());
    let call = &tree.subprogram_calls[*call];
    let callee = call.called_subprogram.as_ref().expect("callee");
    assert!(callee.package.is_none() && callee.impl_name.is_none());
    let name = callee.type_name.as_str();
    let pkg = ident(&thread.package);
    let Some(Classifier::Type(sub)) = db.find_classifier(&format!("{pkg}::{name}")) else {
        panic!("subprogram declaration not found");
    };
    let [parameter] = sub.features.as_slice() else {
        panic!("expected one parameter")
    };
    assert_eq!(parameter.kind, FeatureKind::Parameter);
    let [link] = item.connections.as_slice() else {
        panic!("expected one parameter connection")
    };
    let link = &tree.connections[*link];
    assert_eq!(link.kind, ConnectionKind::Parameter);
    assert!(!link.is_bidirectional && link.in_modes.is_empty());
    let (src, dst) = (link.src.as_ref().unwrap(), link.dst.as_ref().unwrap());
    let (arg, port, pointer) = match parameter.direction {
        Some(Direction::Out) => (src, dst, "*"),
        Some(Direction::In) => (dst, src, ""),
        _ => panic!("unsupported parameter direction"),
    };
    assert_eq!(arg.subcomponent.as_ref(), Some(&call.name));
    assert!(arg.feature.as_str().eq_ignore_ascii_case(&parameter.name));
    assert!(port.subcomponent.is_none());
    assert!(
        thread
            .features
            .iter()
            .any(|f| f.name.eq_ignore_ascii_case(port.feature.as_str())
                && f.direction == parameter.direction)
    );
    let ty = parameter
        .classifier
        .as_deref()
        .expect("parameter classifier");
    let property = |name: &str| {
        sub.properties
            .iter()
            .find(|p| p.name.eq_ignore_ascii_case(name))
            .expect("missing callback property")
            .value
            .trim()
    };
    assert!(
        property("source_language")
            .trim_matches(['(', ')'])
            .trim()
            .eq_ignore_ascii_case("C")
    );
    let callback = ident(
        property("source_name")
            .strip_prefix('"')
            .and_then(|s| s.strip_suffix('"'))
            .unwrap(),
    );
    let data_type = format!("{pkg}__{}", ident(ty).to_ascii_lowercase());
    let symbol = format!("{pkg}__{}", ident(name).to_ascii_lowercase());
    let signature = format!("{data_type}{pointer} {}", ident(&parameter.name));
    let wrapper = format!(
        "/* Generated from AADL by the Spar prototype. */\n#include \"subprograms.h\"\n\nvoid {callback}({signature});\n\nvoid {symbol}({signature})\n{{\n  {callback}({});\n}}\n",
        parameter.name
    );
    (symbol, ident(ty).to_owned(), wrapper)
}

fn main() {
    let mut args = env::args().skip(1);
    let usage = "usage: pok-aadl [--stm32l475] ROOT NEW_OUTPUT_DIRECTORY AADL_FILE [AADL_FILE ...]";
    let first = args.next().expect(usage);
    let arm = first == "--stm32l475";
    let root = if arm {
        args.next().expect(usage)
    } else {
        first
    };
    let out = args.next().expect(usage);
    let inputs: Vec<_> = args
        .map(|p| (p.clone(), fs::read_to_string(p).unwrap()))
        .collect();
    assert!(!inputs.is_empty(), "{usage}");
    let db = Database::from_aadl(&inputs);
    let root = db
        .instantiate(&root)
        .expect("system root")
        .to_serializable();
    let parts: Vec<_> = root
        .children
        .iter()
        .filter(|n| n.category == spar_hir::ComponentCategory::Process)
        .collect();
    let out = Path::new(&out);
    if arm {
        arm::generate(&root, &parts, out);
        return;
    }
    let mode = if parts.len() == 1 {
        let [p] = parts.as_slice() else {
            unreachable!()
        };
        match p.children[0].features[0].kind {
            FeatureKind::EventPort => "event",
            FeatureKind::EventDataPort => "buffer",
            FeatureKind::DataPort => "blackboard",
            _ => panic!("unsupported local port"),
        }
    } else if parts.iter().all(|p| p.features.is_empty()) {
        "threads"
    } else {
        let sampling = parts[0].features[0].kind == FeatureKind::DataPort;
        assert_eq!(parts.len(), 2);
        let recovery = parts
            .iter()
            .flat_map(|p| &p.children)
            .any(|t| t.properties.contains_key("POK::Recovery_Errors"));
        let calls: Vec<_> = parts.iter().map(|p| wrappers(&db, p)).collect();
        native::generate(&db, &root, &parts, out, sampling, recovery, &calls);
        return;
    };
    local::generate(&db, &root, &parts, out, mode);
}
