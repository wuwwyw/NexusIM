"""Check the Git index for NexusIM settings without printing their values."""

import os
from pathlib import Path
import re
import subprocess
import sys


ROOT = Path(__file__).resolve().parents[1]
PRIVATE = re.compile(
    rb"NEXUSIM_(DB_PASSWORD|MQ_PASSWORD|ES_PASSWORD|SMS_ID|SMS_SECRET|"
    rb"SMS_TEST_PHONE|ASR_KEY|ASR_SECRET|ES_CA_FILE)"
)


def git_paths(*args, patterns=None):
    result = subprocess.run(["git", *args], cwd=ROOT, input=patterns,
                            stdout=subprocess.PIPE, stderr=subprocess.PIPE)
    # git grep exits with 1 when no file matches.
    if result.returncode and not (args[0] == "grep" and result.returncode == 1):
        raise RuntimeError(f"git {args[0]} 执行失败，请检查仓库状态")
    return {os.fsdecode(p) for p in result.stdout.split(b"\0") if p}


def private_values():
    values = set()
    files = {ROOT / ".env"}
    if os.getenv("NEXUSIM_ENV_FILE"):
        files.add(Path(os.environ["NEXUSIM_ENV_FILE"]))
    for path in files:
        if path == ROOT / ".env" and not path.exists():
            continue
        for line in path.read_bytes().splitlines():
            key, _, value = line.partition(b"=")
            if PRIVATE.fullmatch(key) and value:
                values.add(value)
    for key, value in os.environ.items():
        if PRIVATE.fullmatch(key.encode()) and value:
            values.add(value.encode())
    return values


def main():
    files = git_paths("ls-files", "--cached", "-z")
    if not files:
        print("Git 索引为空，请先暂存准备提交的文件。")
        return 1

    flagged = git_paths("ls-files", "--cached", "--ignored", "--exclude-standard", "-z")
    flagged.update(p for p in files if Path(p).name == ".env")
    grep = ("grep", "--cached", "--no-textconv", "-a", "-l", "-z")
    values = private_values()
    if values:
        # Use stdin so that credentials never appear in command-line arguments.
        flagged.update(git_paths(*grep, "-F", "-f", "-", "--",
                                 patterns=b"\n".join(values) + b"\n"))

    # Also catch a filled template and hard-coded settings on a fresh clone.
    flagged.update(git_paths(
        *grep, "-E", "-e", "^" + PRIVATE.pattern.decode() + "=[[:space:]]*[^[:space:]]",
        "-e", r'(ODB_PSWD|MQ_PSWD|NEXUS_ES_PASSWORD|SMS_ID|SMS_SECRET|ASR_key|ASR_Secret)[[:space:]]*=[[:space:]]*"[^"]+"',
        "-e", "-----BEGIN ([A-Z0-9]+ )*PRIVATE KEY-----", "--"))
    if flagged:
        print("以下文件可能包含本地配置或凭据，请检查后再提交。")
        for path in sorted(flagged):
            print(f"  {path}")
        return 1
    print(f"已检查 Git 索引中的 {len(files)} 个文件，未命中本地私密配置或密钥规则。")
    return 0


if __name__ == "__main__":
    try:
        sys.exit(main())
    except (OSError, RuntimeError) as exc:
        print(f"检查未完成（{exc}）", file=sys.stderr)
        sys.exit(2)
