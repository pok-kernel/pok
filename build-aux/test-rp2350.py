#                               POK header
#
# The following file is a part of the POK project. Any modification should
# be made according to the POK licence. You CANNOT use this file or a part
# of a file for your own project.
#
# For more information on the POK licence, please see our LICENCE FILE
#
# Please follow the coding guidelines described in doc/CODING_GUIDELINES
#
#                                      Copyright (c) 2026 POK team

"""Check the RP2350 scheduling and memory isolation on substitute QEMU machines."""

import subprocess
import sys
from pathlib import Path

qemu, image = sys.argv[1:3]
riscv = "riscv" in sys.argv[3:]
machine_args = (["-M", "virt", "-bios", "none", "-serial", "stdio"] if riscv else
                ["-M", "mps2-an521", "-serial", "none", "-semihosting-config",
                 "enable=on,target=native,userspace=off"])
run = subprocess.run(
    [qemu, "-nographic", "-monitor", "none", *machine_args,
     "-icount", "shift=0,align=off,sleep=off", "-kernel", image],
    stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True, timeout=12, check=False,
)
print(run.stdout, end="")
if "arinc653_module_clock" in sys.argv[3:]:
    expected = (Path(__file__).resolve().parents[1]
                / "testsuite/unitary_tests/arinc653_module_clock/expected.txt").read_text().splitlines()
    observed = [line for line in run.stdout.splitlines()
                if line.startswith(("[apex-clock]", "POK fault:", "POK Cortex-M",
                                    "POK Hazard3 kernel fault"))]
    if run.returncode != 0 or observed != expected:
        sys.exit(f"QEMU exit {run.returncode}: expected {expected}, got {observed}")
    sys.exit(0)

error_expected = {
    "arinc653_error_fallback": "expected-error-fallback.txt",
    "arinc653_error_backlog": "expected-error-backlog.txt",
    "arinc653_error_backlog_overflow": "expected-error-backlog-overflow.txt",
    "arinc653_error_backlog_restart": "expected-error-backlog-restart.txt",
    "arinc653_error_backlog_cold_restart": "expected-error-backlog-cold-restart.txt",
    "arinc653_error_create_normal": "expected-error-create-normal.txt",
    "arinc653_error_unread": "expected-error-unread.txt",
    "arinc653_error_module_fallback": "expected-error-module-fallback.txt",
    "arinc653_error_module_handler": "expected-error-module-handler.txt",
    "arinc653_error_module_shutdown": "expected-error-module-shutdown.txt",
    "arinc653_error_hm_restart": "expected-error-hm-restart.txt",
    "arinc653_error_hm_cold_restart": "expected-error-hm-cold-restart.txt",
}
error_scenario = next((mode for mode in sys.argv[3:] if mode in error_expected), None)
if error_scenario in error_expected:
    expected_name = error_expected[error_scenario]
    expected_path = (Path(__file__).resolve().parents[1]
                     / "testsuite/unitary_tests/arinc653_process" / expected_name)
    expected = expected_path.read_text().splitlines()
    observed = [line for line in run.stdout.splitlines()
                if line.startswith(("[apex-error-fallback]", "POK fault:",
                                    "POK Cortex-M", "POK Hazard3 kernel fault"))]
    if run.returncode != 0 or observed != expected:
        sys.exit(f"QEMU exit {run.returncode}: expected {expected}, got {observed}")
    sys.exit(0)

if "arinc653_idle" in sys.argv[3:]:
    expected = ["[apex-idle] Requesting IDLE",
                "[apex-idle] Peer ran beyond a subsequent idle window"]
    observed = [line for line in run.stdout.splitlines()
                if line.startswith(("[apex-idle]", "POK fault:", "POK Cortex-M",
                                    "POK Hazard3 kernel fault"))]
    if run.returncode != 0 or observed != expected:
        sys.exit(f"QEMU exit {run.returncode}: expected {expected}, got {observed}")
    sys.exit(0)

if any(mode.startswith("small-apex-numeric") for mode in sys.argv[3:]):
    restart = "cold" if "cold-restart" in sys.argv[3:] else "warm"
    expected = ["[numeric] before divide", "[numeric] divide attributed to worker",
                f"[hm] public {restart} restart verified"]
    if any(mode.startswith("small-apex-numeric-process-restart") for mode in sys.argv[3:]):
        expected[-1] = "[numeric] Reporter restarted at its entry point"
    if any(mode.startswith("small-apex-numeric-resume") for mode in sys.argv[3:]):
        expected[-1] = "[numeric] Reporter resumed its saved context"
    if any(mode.startswith("small-apex-numeric-retry") for mode in sys.argv[3:]):
        expected[-1] = "[numeric] Reporter retried the faulting divide"
    observed = [line for line in run.stdout.splitlines()
                if line.startswith(("[numeric]", "[hm]", "POK fault:", "POK Cortex-M"))]
    if run.returncode != 0 or observed != expected:
        sys.exit(f"QEMU exit {run.returncode} (expected 0): expected {expected}, got {observed}")
    sys.exit(0)

if "small-apex-event-broadcast" in sys.argv[3:]:
    expected = ["[event] one signal released both blocked waiters"]
    observed = [line for line in run.stdout.splitlines()
                if line.startswith(("[event]", "POK fault:", "POK Cortex-M",
                                    "POK Hazard3 kernel fault"))]
    if run.returncode != 0 or observed != expected:
        sys.exit(f"QEMU exit {run.returncode} (expected 0): expected {expected}, got {observed}")
    sys.exit(0)

if "small-apex-event-reference" in sys.argv[3:]:
    expected = ["[apex-process] Event waiter lifecycle verified"]
    observed = [line for line in run.stdout.splitlines()
                if line.startswith(("[apex-process]", "POK fault:", "POK Cortex-M",
                                    "POK Hazard3 kernel fault"))]
    if run.returncode != 0 or observed != expected:
        sys.exit(f"QEMU exit {run.returncode} (expected 0): expected {expected}, got {observed}")
    sys.exit(0)

if "process-priority" in sys.argv[3:]:
    expected = ["[apex-process] SET_PRIORITY changed current but not base priority"]
    observed = [line for line in run.stdout.splitlines()
                if line.startswith(("[apex-process]", "POK fault:", "POK Cortex-M",
                                    "POK Hazard3 kernel fault"))]
    if run.returncode != 0 or observed != expected:
        sys.exit(f"QEMU exit {run.returncode} (expected 0): expected {expected}, got {observed}")
    sys.exit(0)

if "small-apex-ready-peer" in sys.argv[3:]:
    expected = ["[apex-process] Ready-peer suspend, resume and stop verified"]
    observed = [line for line in run.stdout.splitlines()
                if line.startswith(("[apex-process]", "POK fault:", "POK Cortex-M",
                                    "POK Hazard3 kernel fault"))]
    if run.returncode != 0 or observed != expected:
        sys.exit(f"QEMU exit {run.returncode} (expected 0): expected {expected}, got {observed}")
    sys.exit(0)

if "small-apex-timed-sleeper" in sys.argv[3:]:
    expected = ["[apex-process] Timed sleeper cancellation and resume verified"]
    observed = [line for line in run.stdout.splitlines()
                if line.startswith(("[apex-process]", "POK fault:", "POK Cortex-M",
                                    "POK Hazard3 kernel fault"))]
    if run.returncode != 0 or observed != expected:
        sys.exit(f"QEMU exit {run.returncode} (expected 0): expected {expected}, got {observed}")
    sys.exit(0)

if "start-overflow" in sys.argv[3:]:
    expected_file = (Path(__file__).resolve().parents[1] /
                     "testsuite/unitary_tests/arinc653_process/expected-startup-overflow.txt")
    expected = expected_file.read_text().splitlines()
    observed = [line for line in run.stdout.splitlines()
                if line.startswith(("[apex-start-overflow]", "POK fault:",
                                    "POK Cortex-M", "POK Hazard3"))]
    if run.returncode != 0 or observed != expected:
        sys.exit(f"QEMU exit {run.returncode} (expected 0): expected {expected}, got {observed}")
    sys.exit(0)

delayed_start_modes = {
    "small-apex-delayed-start": [],
    "small-apex-periodic-start": ["[apex-process] Periodic release after DELAYED_START verified"],
    "small-apex-restart-delay": ["[apex-process] Delayed restart reentered the stopped worker"],
}
delayed_start_mode = next((mode for mode in sys.argv[3:] if mode in delayed_start_modes), None)
if delayed_start_mode is not None:
    expected = ["[apex-process] Startup DELAYED_START honored its release time"]
    if delayed_start_mode == "small-apex-restart-delay":
        expected.extend(delayed_start_modes[delayed_start_mode])
    expected.append("[apex-process] Normal DELAYED_START honored its release time")
    if delayed_start_mode == "small-apex-periodic-start":
        expected.extend(delayed_start_modes[delayed_start_mode])
    observed = [line for line in run.stdout.splitlines()
                if line.startswith(("[apex-process]", "POK fault:", "POK Cortex-M",
                                    "POK Hazard3 kernel fault"))]
    if run.returncode != 0 or observed != expected:
        sys.exit(f"QEMU exit {run.returncode} (expected 0): expected {expected}, got {observed}")
    sys.exit(0)

if "stop-self" in sys.argv[3:]:
    expected = ["[apex-process] STOP_SELF became DORMANT without returning"]
    observed = [line for line in run.stdout.splitlines()
                if line.startswith(("[apex-process]", "POK fault:", "POK Cortex-M",
                                    "POK Hazard3 kernel fault"))]
    if run.returncode != 0 or observed != expected:
        sys.exit(f"QEMU exit {run.returncode} (expected 0): expected {expected}, got {observed}")
    sys.exit(0)

if "process-id" in sys.argv[3:]:
    expected = ["[apex-process] Worker identity and RUNNING status verified"]
    observed = [line for line in run.stdout.splitlines()
                if line.startswith(("[apex-process]", "POK fault:", "POK Cortex-M",
                                    "POK Hazard3 kernel fault"))]
    if run.returncode != 0 or observed != expected:
        sys.exit(f"QEMU exit {run.returncode} (expected 0): expected {expected}, got {observed}")
    sys.exit(0)

event_results = {
    "event-expiry": "[event] suspended wait deadline verified",
    "event-grant": "[event] pre-deadline suspended grant survived expiry",
    "event-resume-pending": "[event] resumed waiter remained blocked until signal",
}
expected_events = [marker for mode, marker in event_results.items() if mode in sys.argv[3:]]
if expected_events:
    expected = expected_events
    observed = [line for line in run.stdout.splitlines()
                if line.startswith(("[event]", "POK fault:", "POK Cortex-M33 fault",
                                    "POK Hazard3 kernel fault"))]
    if run.returncode != 0 or observed != expected:
        sys.exit(f"QEMU exit {run.returncode} (expected 0): expected {expected}, got {observed}")
    sys.exit(0)

if "blackboard-suspend" in sys.argv[3:]:
    expected = ["[blackboard] suspended reader resumed with displayed value"]
    observed = [line for line in run.stdout.splitlines()
                if line.startswith(("[blackboard]", "POK fault:"))]
    if run.returncode != 0 or observed != expected:
        sys.exit(f"QEMU exit {run.returncode} (expected 0): expected {expected}, got {observed}")
    sys.exit(0)

if "blackboard-stop" in sys.argv[3:]:
    expected = ["[blackboard] stopped reader cancellation verified"]
    observed = [line for line in run.stdout.splitlines()
                if line.startswith(("[blackboard]", "POK fault:"))]
    if run.returncode != 0 or observed != expected:
        sys.exit(f"QEMU exit {run.returncode} (expected 0): expected {expected}, got {observed}")
    sys.exit(0)

if "blackboard-blocking" in sys.argv[3:]:
    expected = ["[blackboard] timeout and blocking wakeup verified"]
    observed = [line for line in run.stdout.splitlines()
                if line.startswith(("[blackboard]", "POK fault:"))]
    if run.returncode != 0 or observed != expected:
        sys.exit(f"QEMU exit {run.returncode} (expected 0): expected {expected}, got {observed}")
    sys.exit(0)

if "blackboard" in sys.argv[3:]:
    expected = ["[blackboard] single-thread polling verified"]
    observed = [line for line in run.stdout.splitlines()
                if line.startswith(("[blackboard]", "POK fault:", "POK Cortex-M33 fault",
                                    "POK Cortex-M4 fault", "POK Hazard3 kernel fault"))]
    if run.returncode != 0 or observed != expected:
        sys.exit(f"QEMU exit {run.returncode} (expected 0): expected {expected}, got {observed}")
    sys.exit(0)

if "buffer-copy-waiter" in sys.argv[3:]:
    expected = ["[buffer] copy lock waiter count verified"]
    observed = [line for line in run.stdout.splitlines()
                if line.startswith(("[buffer]", "POK fault:", "POK Cortex-M33 fault",
                                    "POK Cortex-M4 fault", "POK Hazard3 kernel fault"))]
    if run.returncode != 0 or observed != expected:
        sys.exit(f"QEMU exit {run.returncode} (expected 0): expected {expected}, got {observed}")
    sys.exit(0)

if "buffer-full-send" in sys.argv[3:]:
    expected = ["[buffer] full-send timeout, wakeup, and FIFO verified"]
    observed = [line for line in run.stdout.splitlines()
                if line.startswith(("[buffer]", "POK fault:", "POK Cortex-M33 fault",
                                    "POK Cortex-M4 fault", "POK Hazard3 kernel fault"))]
    if run.returncode != 0 or observed != expected:
        sys.exit(f"QEMU exit {run.returncode} (expected 0): expected {expected}, got {observed}")
    sys.exit(0)

if "buffer-sender-suspend" in sys.argv[3:]:
    expected = ["[buffer] suspended sender resumed with its reservation"]
    observed = [line for line in run.stdout.splitlines()
                if line.startswith(("[buffer]", "POK fault:", "POK Cortex-M33 fault",
                                    "POK Cortex-M4 fault", "POK Hazard3 kernel fault"))]
    if run.returncode != 0 or observed != expected:
        sys.exit(f"QEMU exit {run.returncode} (expected 0): expected {expected}, got {observed}")
    sys.exit(0)

if "buffer-sender-stop" in sys.argv[3:]:
    expected = ["[buffer] stopped sender cancellation verified"]
    observed = [line for line in run.stdout.splitlines()
                if line.startswith(("[buffer]", "POK fault:", "POK Cortex-M33 fault",
                                    "POK Cortex-M4 fault", "POK Hazard3 kernel fault"))]
    if run.returncode != 0 or observed != expected:
        sys.exit(f"QEMU exit {run.returncode} (expected 0): expected {expected}, got {observed}")
    sys.exit(0)

if "buffer-sender-stop-grant" in sys.argv[3:]:
    expected = ["[buffer] stopped sender grant reclaimed"]
    observed = [line for line in run.stdout.splitlines()
                if line.startswith(("[buffer]", "POK fault:", "POK Cortex-M33 fault",
                                    "POK Cortex-M4 fault", "POK Hazard3 kernel fault"))]
    if run.returncode != 0 or observed != expected:
        sys.exit(f"QEMU exit {run.returncode} (expected 0): expected {expected}, got {observed}")
    sys.exit(0)

if "buffer-suspend" in sys.argv[3:]:
    expected = ["[buffer] suspended receiver resumed with its reservation"]
    observed = [line for line in run.stdout.splitlines()
                if line.startswith(("[buffer]", "POK fault:", "POK Cortex-M33 fault",
                                    "POK Cortex-M4 fault", "POK Hazard3 kernel fault"))]
    if run.returncode != 0 or observed != expected:
        sys.exit(f"QEMU exit {run.returncode} (expected 0): expected {expected}, got {observed}")
    sys.exit(0)

if "buffer-stop" in sys.argv[3:]:
    expected = ["[buffer] stopped receiver cancellation verified"]
    observed = [line for line in run.stdout.splitlines()
                if line.startswith(("[buffer]", "POK fault:", "POK Cortex-M33 fault",
                                    "POK Cortex-M4 fault", "POK Hazard3 kernel fault"))]
    if run.returncode != 0 or observed != expected:
        sys.exit(f"QEMU exit {run.returncode} (expected 0): expected {expected}, got {observed}")
    sys.exit(0)

if "buffer-stop-grant" in sys.argv[3:]:
    expected = ["[buffer] stopped receiver grant reclaimed"]
    observed = [line for line in run.stdout.splitlines()
                if line.startswith(("[buffer]", "POK fault:", "POK Cortex-M33 fault",
                                    "POK Cortex-M4 fault", "POK Hazard3 kernel fault"))]
    if run.returncode != 0 or observed != expected:
        sys.exit(f"QEMU exit {run.returncode} (expected 0): expected {expected}, got {observed}")
    sys.exit(0)

if "buffer-blocking" in sys.argv[3:]:
    expected = ["[buffer] timeout and blocking receive wakeup verified"]
    observed = [line for line in run.stdout.splitlines()
                if line.startswith(("[buffer]", "POK fault:", "POK Cortex-M33 fault",
                                    "POK Cortex-M4 fault", "POK Hazard3 kernel fault"))]
    if run.returncode != 0 or observed != expected:
        sys.exit(f"QEMU exit {run.returncode} (expected 0): expected {expected}, got {observed}")
    sys.exit(0)

if "buffer" in sys.argv[3:]:
    expected = ["[buffer] single-thread polling verified"]
    observed = [line for line in run.stdout.splitlines()
                if line.startswith(("[buffer]", "POK fault:", "POK Cortex-M33 fault",
                                    "POK Cortex-M4 fault", "POK Hazard3 kernel fault"))]
    if run.returncode != 0 or observed != expected:
        sys.exit(f"QEMU exit {run.returncode} (expected 0): expected {expected}, got {observed}")
    sys.exit(0)

if any(mode in sys.argv[3:] for mode in ("sampling", "report", "handler", "handler-send")):
    if "handler-send" in sys.argv[3:]:
        expected = ["[hm] framed queue sends from error handler verified"]
    elif "handler" in sys.argv[3:]:
        expected = ["[hm] application report", "[hm] application error attributed to worker"]
        if "warm-restart" in sys.argv[3:]:
            expected.append("[hm] public warm restart verified")
    elif "report" in sys.argv[3:]:
        expected = ["[hm] application report"]
    else:
        expected = ["[sampling] latest value, expiry and endpoint checks passed"]
    observed = [line for line in run.stdout.splitlines()
                if line.startswith(("[sampling]", "[hm]", "POK fault:", "POK Cortex-M33 fault",
                                    "POK Hazard3 kernel fault"))]
    if run.returncode != 0 or observed != expected:
        sys.exit(f"QEMU exit {run.returncode} (expected 0): expected {expected}, got {observed}")
    sys.exit(0)

semaphore_markers = {
    "semaphore": "[semaphore] nonblocking checks passed",
    "semaphore-blocking": "[semaphore] timeout and blocking wakeup verified",
    "semaphore-lifecycle": "[semaphore] suspended grant verified",
    "semaphore-stop": "[semaphore] stopped waiter cancellation verified",
}
semaphore_mode = next((mode for mode in semaphore_markers if mode in sys.argv[3:]), None)
if semaphore_mode is not None:
    expected = [semaphore_markers[semaphore_mode]]
    observed = [line for line in run.stdout.splitlines()
                if line.startswith(("[semaphore]", "[event]", "POK fault:",
                                    "POK Cortex-M33 fault", "POK Cortex-M4 fault",
                                    "POK Hazard3 kernel fault"))]
    if run.returncode != 0 or observed != expected:
        sys.exit(f"QEMU exit {run.returncode} (expected 0): expected {expected}, got {observed}")
    sys.exit(0)

expected = [
    "[rp2350] A",
    "[rp2350] B",
    "POK fault: partition PMP data" if riscv else "POK fault: partition MPU data",
    "[rp2350] A resumed",
    "[rp2350] B restarted cold; PASS",
]
observed = [line for line in run.stdout.splitlines()
            if line.startswith(("[rp2350]", "POK fault:", "POK Cortex-M33 fault",
                                "POK Hazard3 kernel fault"))]
if run.returncode != 0 or observed != expected:
    sys.exit(f"QEMU exit {run.returncode} (expected 0): expected {expected}, got {observed}")
