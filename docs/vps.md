# The fuzzers on a VPS

`tools/overfuzz.py` runs the fuzzers of OverRosa in a terminal on Linux. The screen follows the console of `tools/overfuzz.ps1`: green text, uppercase labels, and the state of every job of the stream. A VPS with Ubuntu and an SSH client is enough. PuTTY works. The program builds the fuzzers with clang, AddressSanitizer and libFuzzer. It needs no game file.

This page is about the fuzzers. The game server is a Windows program (see [server-host.md](server-host.md)).

## Docker

The image has clang, the program and tmux. The entrypoint starts the fuzzer in a tmux session and keeps the container open, so an SSH session can attach at any time.

1. Install Docker and get the code:

        sudo apt update
        sudo apt install -y docker.io
        sudo systemctl enable --now docker
        git clone https://github.com/TheGreatVulpzin/OverRosa.git ~/overrosa
        cd ~/overrosa

2. Build the image. The first build takes a few minutes:

        sudo docker build -t overfuzz .

3. Start the container. The repository is mounted at `/app`, so the corpus stays in `build` on the VPS and a `git pull` reaches the next stream:

        sudo docker run -d --name overfuzz --restart unless-stopped \
            -e OVERFUZZ_MINUTES=480 -e OVERFUZZ_MEMORY=1024 \
            -v "$PWD:/app" overfuzz

   The environment wins over `overfuzz.ini`. To use the file, remove the `-e` options.

4. Open the screen over SSH:

        sudo docker exec -it overfuzz tmux attach -t overfuzz

   Detach with Ctrl+B, then D. The job continues. When you close PuTTY, the job also continues.

5. Stop the container, or remove it:

        sudo docker stop overfuzz
        sudo docker rm overfuzz

After `git pull` in `~/overrosa`, the next stream uses the new code. Restart the container to use it at once:

        sudo docker restart overfuzz

A bug in a fuzzer runs as root inside the container. The container opens no port.

## Run in tmux, without Docker

1. Install the tools and get the code:

        sudo apt update
        sudo apt install -y clang g++-multilib git tmux
        git clone https://github.com/TheGreatVulpzin/OverRosa.git ~/overrosa
        cd ~/overrosa

2. Build the fuzzers. The output shows `BUILD OK` for each target:

        python3 tools/overfuzz.py --build-only

3. Start the screen in tmux:

        tmux new -s fuzz
        python3 tools/overfuzz.py --minutes 480

4. Detach with Ctrl+B, then D. Come back with `tmux attach -t fuzz`.

## Settings

The command line wins. Then come the environment, the file `overfuzz.ini` in the repository root, and the defaults.

| Setting | Command line | Environment | INI key | Default |
| --- | --- | --- | --- | --- |
| Time of the stream | `--minutes 480` | `OVERFUZZ_MINUTES` | `minutes` | 30 |
| Target | `--target wire` | `OVERFUZZ_TARGET` | `target` | all |
| CPU priority | `--priority idle` | `OVERFUZZ_PRIORITY` | `priority` | below |
| Memory limit (MB) | `--memory 512` | `OVERFUZZ_MEMORY` | `memory` | 1024 |
| Settings file | `--config path` | `OVERFUZZ_CONFIG` | | `overfuzz.ini` |

Copy `tools/overfuzz.ini.example` to `overfuzz.ini` to keep the settings for the next run. The targets are `offer`, `request`, `head`, `media`, `host`, `wire`, `image` and `script`.

With `--plain`, there is no screen and libFuzzer prints its own lines. It suits a log file.

The screen needs at least 76 columns and 23 rows. Use 80 columns and 30 rows for the full panel with the throughput line.

## The screen

- The table lists every job of the stream. The current job has `>`.
- A new stream starts with the last run of each job and the events of the stream before. The `ERR` column counts the crashes of each job. The detail of a waiting job shows its last run and its last error.
- `Q` stops the job and keeps the corpus. Ctrl+C does the same.
- A crash ends the stream at once. The container starts a new stream after 10 seconds.

## Results

A crash marks the job as `ABEND OOM`, `ABEND TIME`, `ABEND OOB` or `ABEND CRASH` in the table, and the system log shows the line of libFuzzer in red. A crash is a file `build/fuzz_<target>/crash-*`. An out-of-memory or a timeout leaves `oom-*` or `timeout-*` in the same folder.

The file `build/overfuzz-events.log` gets one line for each job start, crash and end, with the artifact of a crash. The container starts a new stream after 10 seconds, but the file stays.

Copy a crash file to the PC with `pscp`:

    pscp -r user@vps:~/overrosa/build/fuzz_*/crash-* .

The report at the end of the stream gives the number of executions, the features and the corpus files of each job. A stream with no crash ends with `NO CRASH FOUND`.

## Limits

- The fuzzer uses one core. One vCPU is enough.
- The target `media` takes its first inputs from `build/client_test`. Copy that folder from the PC to the VPS to start from real models, sounds and pictures.
- The build on x86-64 tests the same readers as the x86 build on Windows. A crash can show on one of the two only.
- Leak detection is off, as in the Windows tool. A leak is not a crash.
- The files that the container writes to `build` belong to root on the VPS. Use `sudo` to delete them.
