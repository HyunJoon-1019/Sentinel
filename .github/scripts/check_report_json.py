#!/usr/bin/env python3
"""공개한 샘플 크래시 리포트가 유효한 JSON 이고, README 가 설명하는 항목을
실제로 담고 있는지 확인한다.

이 검사를 두는 이유가 있다. 리포트 라이터는 크래시 핸들러 안에서 도는
async-signal-safe 코드라 JSON 직렬화를 손으로 쓴다. 그래서 Windows 경로의
백슬래시를 이스케이프하지 않는 실수가 실제로 났고, 그 상태로 샘플이
공개돼 있었다. `"<repo>\tests\..."` 는 `\t` 가 탭으로 바뀌고 `\c` 에서
파싱이 깨진다. 눈으로는 멀쩡해 보이므로 기계가 확인해야 한다.
"""
import json
import sys
from pathlib import Path

REPORT = Path("docs/sample-report.json")

# README 가 리포트의 내용이라고 설명하는 항목들
TOP_REQUIRED = [
    "sentinel_version",
    "platform",
    "crash",
    "memory",
    "event_timeline",
    "threads",
    "statistics",
]
CRASH_REQUIRED = ["exception", "diagnosis", "thread_id", "stacktrace"]
MEMORY_REQUIRED = ["state", "alloc_thread", "alloc_stack", "free_stack", "lifetime_us"]


def check_section(data, name, required):
    section = data.get(name)
    if not isinstance(section, dict):
        print("  FAIL    '{}' 가 객체가 아닙니다".format(name))
        return False

    ok = True
    for key in required:
        if key in section:
            print("  ok      {}.{}".format(name, key))
        else:
            print("  MISSING {}.{}".format(name, key))
            ok = False
    return ok


def main() -> int:
    if not REPORT.is_file():
        print("{} 를 찾을 수 없습니다.".format(REPORT))
        return 1

    raw = REPORT.read_text(encoding="utf-8")

    try:
        data = json.loads(raw)
    except ValueError as exc:
        print("  FAIL    유효한 JSON 이 아닙니다: {}".format(exc))
        pos = getattr(exc, "pos", None)
        if pos is not None:
            print("          주변: ...{}...".format(raw[max(0, pos - 60):pos + 40]))
        return 1

    print("  ok      JSON 파싱 ({} bytes, 최상위 키 {}개)".format(len(raw), len(data)))

    ok = True
    for key in TOP_REQUIRED:
        if key in data:
            print("  ok      {}".format(key))
        else:
            print("  MISSING {}".format(key))
            ok = False

    ok = check_section(data, "crash", CRASH_REQUIRED) and ok
    ok = check_section(data, "memory", MEMORY_REQUIRED) and ok

    # 스택 트레이스가 비어 있으면 샘플로서 의미가 없다
    trace = data.get("crash", {}).get("stacktrace")
    if isinstance(trace, list) and trace:
        print("  ok      crash.stacktrace 프레임 {}개".format(len(trace)))
    else:
        print("  FAIL    crash.stacktrace 가 비어 있습니다")
        ok = False

    # 경로가 탭으로 깨지지 않았는지 확인한다. 이스케이프를 빠뜨리면
    # 백슬래시가 제어문자로 바뀌어 조용히 사라진다.
    bad_paths = []
    for frame in trace if isinstance(trace, list) else []:
        path = frame.get("file", "")
        if any(c in path for c in "\t\n\r\b\f"):
            bad_paths.append(path)
    if bad_paths:
        print("  FAIL    경로에 제어문자가 들어 있습니다 (백슬래시 이스케이프 누락):")
        for p in bad_paths:
            print("          {!r}".format(p))
        ok = False
    else:
        print("  ok      스택 프레임 경로에 제어문자 없음")

    print("---")
    print("판정: {}".format("통과" if ok else "실패"))
    return 0 if ok else 1


if __name__ == "__main__":
    sys.exit(main())
