# The fuzzers on a VPS

`tools/overfuzz.py` runs the fuzzers of OverRosa in any terminal on Linux. A VPS with Ubuntu and an SSH client is enough. PuTTY works. The program builds the fuzzers with clang, AddressSanitizer and libFuzzer. It needs no game file. The console on Windows stays in `tools/overfuzz.ps1`.

This page is about the fuzzers. The game server is a Windows program (see [server-host.md](server-host.md)).

## 1. Install the tools

Open a session on the VPS, then run:

    sudo apt update
    sudo apt install -y clang git tmux

The program needs libFuzzer, and the package `clang` has it. If the link reports `cannot find -lclang_rt.fuzzer-x86_64`, install the runtime of your version, for example `sudo apt install libclang-rt-18-dev`.

## 2. Get the code

    git clone https://github.com/TheGreatVulpzin/OverRosa.git ~/overrosa
    cd ~/overrosa

## 3. Build the fuzzers

    python3 tools/overfuzz.py --build-only

The output shows `BUILD OK` for the six targets. A build takes about 1 minute. The log of each target is in `build/fuzz_<target>/build.log`.

## 4. Start a run that survives the SSH session

    tmux new -s fuzz
    python3 tools/overfuzz.py --minutes 480

The program shows the screen of OverFuzz. Detach from tmux with Ctrl+B, then D. The job continues when PuTTY closes. Come back with:

    tmux attach -t fuzz

Press Q to stop the job. The corpus stays in `build/fuzz_<target>/corpus`.

| Option | Use |
| --- | --- |
| `--minutes 480` | The time of the whole job stream, divided between the targets. |
| `--target wire` | One target: `offer`, `request`, `head`, `media`, `host`, `wire`. |
| `--priority idle` | The fuzzer gives the CPU to other work on the VPS. |
| `--memory 512` | The memory limit of the fuzzer. Use 512 on a VPS with 1 GB. |
| `--rebuild` | Build again although no source changed. |
| `--plain` | No screen. libFuzzer prints its own lines. |

## 5. Get the result

A crash is a file `build/fuzz_<target>/crash-*`. Copy it to the PC with `pscp`, from the PuTTY package:

    pscp -r user@vps:~/overrosa/build/fuzz_*/crash-* .

The report at the end of the run gives the number of executions, the features and the corpus files of each target. A run with no crash ends with `NO CRASH FOUND`.

## Limits

- The fuzzer uses one core. One vCPU is enough.
- The target `media` takes its first inputs from `build/client_test`. Copy that folder from the PC to the VPS to start from real models, sounds and pictures. Without it the target starts from an empty input.
- The build on x86-64 tests the same readers as the x86 build on Windows. A crash can show on one of the two only.
- Leak detection is off, as in the Windows tool. A leak is not a crash.
