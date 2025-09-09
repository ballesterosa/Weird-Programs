"""Run weird machines to reporduce the results on the paper (section 5)"""

import argparse
import os
import subprocess
import time
import util

file_path = os.path.dirname(os.path.abspath(__file__))
LOG_PATH = os.path.join(file_path, "./logs")
MEASURE_ITER = 1000
MIN_EC_ACC = 0.95


def measure_acc_runtime(wm: str, log_file: str, trials: int, timeout: int, ec: bool):
    """Measure the accuracy and runtime of a circuit"""
    # create the result csv file if not exist
    if not os.path.exists(log_file):
        with open(log_file, "w", encoding="utf-8") as ofile:
            ofile.write("Timestamp,Name,Accuracy (%),Runtime (us)\n")

    # stop measuring when the timeout expires
    end = (time.time() + timeout * 60) if timeout != -1 else None

    # run the circuit and append results to `result_path`
    short_name = util.short_filename(wm)
    for t in range(trials):
        util.rprint(
            f"Running {short_name}" + (" (EC)" if ec else "") + f": {t + 1}/{trials}"
        )
        try:
            left = None if end is None else (end - time.time())
            results = util.run_circuit(wm, MEASURE_ITER, ec, left)
            with open(log_file, "a", encoding="utf-8") as ofile:
                for name, acc, runtime in results:
                    ofile.write(f"{int(time.time())},{name},{acc:.2f},{runtime:.2f}\n")
        except subprocess.TimeoutExpired:
            print(
                f"[!] Timeout expires while measuring {name}" + (" (EC)" if ec else "")
            )
            return

    print((f"[*] Done measuring {short_name}" + (" (EC)" if ec else "")).ljust(80))


def report(filename: str):
    """Output the median accuracy and runtime for each circuit"""
    output = (
        "Circuit,".ljust(20)
        + "Accuracy (med/mean/std),".rjust(27)
        + "Runtime (med/mean/std)".rjust(29)
        + "\n"
    )
    results = util.median_result(filename, 2)
    for gate_name, outcome in results.items():
        line = (
            f"{gate_name},".ljust(20)
            + (("/".join([f"{r:.2f}%" for r in outcome[0]])) + ",").rjust(27)
            + ("/".join([f"{r:.2f} us" for r in outcome[1]])).rjust(29)
        )
        output += line + "\n"

    print(output)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(
        description="Run WM: measure the accuracy and runtime of weird machines."
    )
    parser.add_argument("filename")
    parser.add_argument(
        "-r",
        "--report",
        action="store_true",
        help="Report the existing results without running the weird machines again",
    )
    parser.add_argument(
        "-i",
        "--iterations",
        type=int,
        default=100,
        help="Number of iterations to measure the accuracy and runtime",
    )
    parser.add_argument(
        "-t",
        "--timeout",
        type=int,
        default=5,
        help="Timeout in minutes for each weird machine",
    )
    parser.add_argument(
        "--ec",
        action="store_true",
        default=False,
        help="Run the weird machine with error correction enabled",
    )
    args = parser.parse_args()

    # create the result directory if not exists
    if not os.path.exists(LOG_PATH):
        os.mkdir(LOG_PATH)

    # report existing results without running experiments
    if not args.report:
        wm_name = util.short_filename(args.filename)
        date_time = time.strftime("%m-%d-%H_%M")
        log_filename = os.path.join(LOG_PATH, f"{wm_name}-{date_time}.csv")
        measure_acc_runtime(
            args.filename, log_filename, args.iterations, args.timeout, args.ec
        )
        print(f"[*] Results are saved to {log_filename}")

    # report median accuracy and runtime
    report(args.filename if args.report else log_filename)
