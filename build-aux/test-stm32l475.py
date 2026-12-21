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

"""Check board UART output and check the semihosting exit status."""

import subprocess
import sys
from pathlib import Path

qemu, image, scenario = sys.argv[1:]
run = subprocess.run(
    [qemu, "-M", "b-l475e-iot01a", "-nographic", "-monitor", "none",
     "-icount", "shift=0,align=off,sleep=off",
     "-semihosting-config", "enable=on,target=native,userspace=off", "-kernel", image],
    capture_output=True, text=True, timeout=12, check=False,
)
print(run.stdout, end="")
if scenario == "arinc653_module_clock":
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
error_scenario = scenario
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

if scenario == "arinc653_idle":
    expected = ["[apex-idle] Requesting IDLE",
                "[apex-idle] Peer ran beyond a subsequent idle window"]
    observed = [line for line in run.stdout.splitlines()
                if line.startswith(("[apex-idle]", "POK fault:", "POK Cortex-M",
                                    "POK Hazard3 kernel fault"))]
    if run.returncode != 0 or observed != expected:
        sys.exit(f"QEMU exit {run.returncode}: expected {expected}, got {observed}")
    sys.exit(0)

if scenario.startswith("small-apex-numeric"):
    restart = "cold" if scenario == "small-apex-numeric-cold" else "warm"
    expected = ["[numeric] before divide", "[numeric] divide attributed to worker",
                f"[hm] public {restart} restart verified"]
    if scenario.startswith("small-apex-numeric-process-restart"):
        expected[-1] = "[numeric] Reporter restarted at its entry point"
    if scenario.startswith("small-apex-numeric-retry"):
        expected[-1] = "[numeric] Reporter retried the faulting divide"
    observed = [line for line in run.stdout.splitlines()
                if line.startswith(("[numeric]", "[hm]", "POK fault:", "POK Cortex-M"))]
    if run.returncode != 0 or observed != expected:
        sys.exit(f"QEMU exit {run.returncode} (expected 0): expected {expected}, got {observed}")
    sys.exit(0)

if scenario == "small-apex-event-broadcast":
    expected = ["[event] one signal released both blocked waiters"]
    observed = [line for line in run.stdout.splitlines()
                if line.startswith(("[event]", "POK fault:", "POK Cortex-M",
                                    "POK Hazard3 kernel fault"))]
    if run.returncode != 0 or observed != expected:
        sys.exit(f"QEMU exit {run.returncode} (expected 0): expected {expected}, got {observed}")
    sys.exit(0)

if scenario == "small-apex-event-reference":
    expected = ["[apex-process] Event waiter lifecycle verified"]
    observed = [line for line in run.stdout.splitlines()
                if line.startswith(("[apex-process]", "POK fault:", "POK Cortex-M",
                                    "POK Hazard3 kernel fault"))]
    if run.returncode != 0 or observed != expected:
        sys.exit(f"QEMU exit {run.returncode} (expected 0): expected {expected}, got {observed}")
    sys.exit(0)

if scenario == "small-apex-process-priority":
    expected = ["[apex-process] SET_PRIORITY changed current but not base priority"]
    observed = [line for line in run.stdout.splitlines()
                if line.startswith(("[apex-process]", "POK fault:", "POK Cortex-M",
                                    "POK Hazard3 kernel fault"))]
    if run.returncode != 0 or observed != expected:
        sys.exit(f"QEMU exit {run.returncode} (expected 0): expected {expected}, got {observed}")
    sys.exit(0)

if scenario == "small-apex-ready-peer":
    expected = ["[apex-process] Ready-peer suspend, resume and stop verified"]
    observed = [line for line in run.stdout.splitlines()
                if line.startswith(("[apex-process]", "POK fault:", "POK Cortex-M",
                                    "POK Hazard3 kernel fault"))]
    if run.returncode != 0 or observed != expected:
        sys.exit(f"QEMU exit {run.returncode} (expected 0): expected {expected}, got {observed}")
    sys.exit(0)

if scenario == "small-apex-timed-sleeper":
    expected = ["[apex-process] Timed sleeper cancellation and resume verified"]
    observed = [line for line in run.stdout.splitlines()
                if line.startswith(("[apex-process]", "POK fault:", "POK Cortex-M",
                                    "POK Hazard3 kernel fault"))]
    if run.returncode != 0 or observed != expected:
        sys.exit(f"QEMU exit {run.returncode} (expected 0): expected {expected}, got {observed}")
    sys.exit(0)

if scenario.startswith("small-apex-start-overflow"):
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
delayed_start_mode = next((mode for mode in [scenario] if mode in delayed_start_modes), None)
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

if scenario == "small-apex-stop-self":
    expected = ["[apex-process] STOP_SELF became DORMANT without returning"]
    observed = [line for line in run.stdout.splitlines()
                if line.startswith(("[apex-process]", "POK fault:", "POK Cortex-M",
                                    "POK Hazard3 kernel fault"))]
    if run.returncode != 0 or observed != expected:
        sys.exit(f"QEMU exit {run.returncode} (expected 0): expected {expected}, got {observed}")
    sys.exit(0)

if scenario == "small-apex-process-id":
    expected = ["[apex-process] Worker identity and RUNNING status verified"]
    observed = [line for line in run.stdout.splitlines()
                if line.startswith(("[apex-process]", "POK fault:", "POK Cortex-M",
                                    "POK Hazard3 kernel fault"))]
    if run.returncode != 0 or observed != expected:
        sys.exit(f"QEMU exit {run.returncode} (expected 0): expected {expected}, got {observed}")
    sys.exit(0)

print(run.stderr, end="", file=sys.stderr)
semaphore_markers = {
    "small-apex-semaphore": "[semaphore] nonblocking checks passed",
    "small-apex-semaphore-blocking": "[semaphore] timeout and blocking wakeup verified",
    "small-apex-semaphore-lifecycle": "[semaphore] suspended grant verified",
    "small-apex-semaphore-stop": "[semaphore] stopped waiter cancellation verified",
}
semaphore_mode = next((mode for mode in semaphore_markers if mode == scenario), None)
if semaphore_mode is not None:
    expected = [semaphore_markers[semaphore_mode]]
    observed = [line for line in run.stdout.splitlines()
                if line.startswith(("[semaphore]", "[event]", "POK fault:",
                                    "POK Cortex-M33 fault", "POK Cortex-M4 fault",
                                    "POK Hazard3 kernel fault"))]
    if run.returncode != 0 or observed != expected:
        sys.exit(f"QEMU exit {run.returncode} (expected 0): expected {expected}, got {observed}")
    sys.exit(0)

if scenario == "small-apex-blackboard-suspend":
    expected = ["[blackboard] suspended reader resumed with displayed value"]
    observed = [line for line in run.stdout.splitlines()
                if line.startswith(("[blackboard]", "POK fault:"))]
    if run.returncode != 0 or observed != expected:
        sys.exit(f"QEMU exit {run.returncode} (expected 0): expected {expected}, got {observed}")
    sys.exit(0)

if scenario == "small-apex-blackboard-stop":
    expected = ["[blackboard] stopped reader cancellation verified"]
    observed = [line for line in run.stdout.splitlines()
                if line.startswith(("[blackboard]", "POK fault:"))]
    if run.returncode != 0 or observed != expected:
        sys.exit(f"QEMU exit {run.returncode} (expected 0): expected {expected}, got {observed}")
    sys.exit(0)

if scenario == "small-apex-blackboard-blocking":
    expected = ["[blackboard] timeout and blocking wakeup verified"]
    observed = [line for line in run.stdout.splitlines()
                if line.startswith(("[blackboard]", "POK fault:"))]
    if run.returncode != 0 or observed != expected:
        sys.exit(f"QEMU exit {run.returncode} (expected 0): expected {expected}, got {observed}")
    sys.exit(0)

if scenario == "small-apex-blackboard":
    expected = ["[blackboard] single-thread polling verified"]
    observed = [line for line in run.stdout.splitlines()
                if line.startswith(("[blackboard]", "POK fault:", "POK Cortex-M33 fault",
                                    "POK Cortex-M4 fault", "POK Hazard3 kernel fault"))]
    if run.returncode != 0 or observed != expected:
        sys.exit(f"QEMU exit {run.returncode} (expected 0): expected {expected}, got {observed}")
    sys.exit(0)

if scenario == "small-apex-buffer-copy-waiter":
    expected = ["[buffer] copy lock waiter count verified"]
    observed = [line for line in run.stdout.splitlines()
                if line.startswith(("[buffer]", "POK fault:", "POK Cortex-M33 fault",
                                    "POK Cortex-M4 fault", "POK Hazard3 kernel fault"))]
    if run.returncode != 0 or observed != expected:
        sys.exit(f"QEMU exit {run.returncode} (expected 0): expected {expected}, got {observed}")
    sys.exit(0)

if scenario == "small-apex-buffer-full-send":
    expected = ["[buffer] full-send timeout, wakeup, and FIFO verified"]
    observed = [line for line in run.stdout.splitlines()
                if line.startswith(("[buffer]", "POK fault:", "POK Cortex-M33 fault",
                                    "POK Cortex-M4 fault", "POK Hazard3 kernel fault"))]
    if run.returncode != 0 or observed != expected:
        sys.exit(f"QEMU exit {run.returncode} (expected 0): expected {expected}, got {observed}")
    sys.exit(0)

if scenario == "small-apex-buffer-sender-suspend":
    expected = ["[buffer] suspended sender resumed with its reservation"]
    observed = [line for line in run.stdout.splitlines()
                if line.startswith(("[buffer]", "POK fault:", "POK Cortex-M33 fault",
                                    "POK Cortex-M4 fault", "POK Hazard3 kernel fault"))]
    if run.returncode != 0 or observed != expected:
        sys.exit(f"QEMU exit {run.returncode} (expected 0): expected {expected}, got {observed}")
    sys.exit(0)

if scenario == "small-apex-buffer-sender-stop":
    expected = ["[buffer] stopped sender cancellation verified"]
    observed = [line for line in run.stdout.splitlines()
                if line.startswith(("[buffer]", "POK fault:", "POK Cortex-M33 fault",
                                    "POK Cortex-M4 fault", "POK Hazard3 kernel fault"))]
    if run.returncode != 0 or observed != expected:
        sys.exit(f"QEMU exit {run.returncode} (expected 0): expected {expected}, got {observed}")
    sys.exit(0)

if scenario == "small-apex-buffer-sender-stop-grant":
    expected = ["[buffer] stopped sender grant reclaimed"]
    observed = [line for line in run.stdout.splitlines()
                if line.startswith(("[buffer]", "POK fault:", "POK Cortex-M33 fault",
                                    "POK Cortex-M4 fault", "POK Hazard3 kernel fault"))]
    if run.returncode != 0 or observed != expected:
        sys.exit(f"QEMU exit {run.returncode} (expected 0): expected {expected}, got {observed}")
    sys.exit(0)

if scenario == "small-apex-buffer-suspend":
    expected = ["[buffer] suspended receiver resumed with its reservation"]
    observed = [line for line in run.stdout.splitlines()
                if line.startswith(("[buffer]", "POK fault:", "POK Cortex-M33 fault",
                                    "POK Cortex-M4 fault", "POK Hazard3 kernel fault"))]
    if run.returncode != 0 or observed != expected:
        sys.exit(f"QEMU exit {run.returncode} (expected 0): expected {expected}, got {observed}")
    sys.exit(0)

if scenario == "small-apex-buffer-stop":
    expected = ["[buffer] stopped receiver cancellation verified"]
    observed = [line for line in run.stdout.splitlines()
                if line.startswith(("[buffer]", "POK fault:", "POK Cortex-M33 fault",
                                    "POK Cortex-M4 fault", "POK Hazard3 kernel fault"))]
    if run.returncode != 0 or observed != expected:
        sys.exit(f"QEMU exit {run.returncode} (expected 0): expected {expected}, got {observed}")
    sys.exit(0)

if scenario == "small-apex-buffer-stop-grant":
    expected = ["[buffer] stopped receiver grant reclaimed"]
    observed = [line for line in run.stdout.splitlines()
                if line.startswith(("[buffer]", "POK fault:", "POK Cortex-M33 fault",
                                    "POK Cortex-M4 fault", "POK Hazard3 kernel fault"))]
    if run.returncode != 0 or observed != expected:
        sys.exit(f"QEMU exit {run.returncode} (expected 0): expected {expected}, got {observed}")
    sys.exit(0)

if scenario == "small-apex-buffer-blocking":
    expected = ["[buffer] timeout and blocking receive wakeup verified"]
    observed = [line for line in run.stdout.splitlines()
                if line.startswith(("[buffer]", "POK fault:", "POK Cortex-M33 fault",
                                    "POK Cortex-M4 fault", "POK Hazard3 kernel fault"))]
    if run.returncode != 0 or observed != expected:
        sys.exit(f"QEMU exit {run.returncode} (expected 0): expected {expected}, got {observed}")
    sys.exit(0)

if scenario == "small-apex-buffer":
    expected = ["[buffer] single-thread polling verified"]
    observed = [line for line in run.stdout.splitlines()
                if line.startswith(("[buffer]", "POK fault:", "POK Cortex-M33 fault",
                                    "POK Cortex-M4 fault", "POK Hazard3 kernel fault"))]
    if run.returncode != 0 or observed != expected:
        sys.exit(f"QEMU exit {run.returncode} (expected 0): expected {expected}, got {observed}")
    sys.exit(0)

expected = ["[hello] Hello from POK"]
expected_status = 0
if scenario == "small-apex-queue-handler-send":
    expected = ["[hm] framed queue sends from error handler verified"]
elif scenario in ("small-apex-handler", "small-apex-warm-restart"):
    expected = ["[hm] application report", "[hm] application error attributed to worker"]
    if scenario == "small-apex-warm-restart":
        expected.append("[hm] public warm restart verified")
elif scenario == "small-apex-report":
    expected = ["[hm] application report"]
elif scenario.startswith("apex-event-resume-pending-"):
    expected = ["[event] resumed waiter remained blocked until signal"]
elif scenario.startswith(("apex-event-suspend-expiry-", "apex-event-suspend-grant-")):
    expected = (["[event] pre-deadline suspended grant survived expiry"]
                if scenario.startswith("apex-event-suspend-grant-")
                else ["[event] suspended wait deadline verified"])
elif scenario.endswith("-schedule"):
    expected = ["[schedule] A", "[schedule] B", "[schedule] A resumed"]
elif scenario.endswith("-fault-single"):
    expected = ["[hello] Before fault", "POK fault: partition usage",
                "[hello] Restarted"]
elif "-mpu-" in scenario or scenario.endswith("-fault-usage"):
    fault = "MPU instruction" if scenario.endswith("-xn") else "MPU data"
    if scenario.endswith("-fault-usage"):
        fault = "usage"
    expected = ["[schedule] A", "[schedule] B",
                f"POK fault: partition {fault}", "[schedule] A continued",
                "[schedule] B restarted cold",
                "[schedule] A resumed"]

observed = [line for line in run.stdout.splitlines()
            if line.startswith(("[hello]", "[schedule]", "[hm]", "[event]", "POK fault:", "POK Cortex-M4 fault"))]
if run.returncode != expected_status or observed != expected:
    sys.exit(f"QEMU exit {run.returncode} (expected {expected_status}): "
             f"expected {expected}, got {observed}")
