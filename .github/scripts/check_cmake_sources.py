#!/usr/bin/env python3
"""CMakeLists.txt 가 가리키는 소스 파일이 모두 저장소에 있는지 확인한다.

이 저장소는 공개용이라 구현부를 뺀 상태로 배포된다. 그래서 빌드를 돌려
확인할 수 없고, 대신 빌드 정의와 실제 파일이 어긋나지 않았는지를 본다.
크래시 테스트나 예제를 지웠는데 CMakeLists 에서 빼지 않은 경우가 걸린다.

foreach 로 도는 타깃 목록은 set(...) 정의를 찾아 펼친다.
"""
import re
import sys
from pathlib import Path

CMAKE = Path("CMakeLists.txt")


def parse_lists(text):
    """set(NAME a b c) 를 {NAME: [a, b, c]} 로 모은다."""
    lists = {}
    for m in re.finditer(r"set\(\s*([A-Za-z_][A-Za-z0-9_]*)\s+([^)]*)\)", text):
        lists[m.group(1)] = m.group(2).split()
    return lists


def loop_source(text, var):
    """foreach(var ${LIST}) 에서 var 가 어느 목록을 도는지 찾는다."""
    m = re.search(
        r"foreach\(\s*" + re.escape(var) + r"\s+\$\{([A-Za-z_][A-Za-z0-9_]*)\}\s*\)",
        text,
    )
    return m.group(1) if m else None


def main() -> int:
    if not CMAKE.is_file():
        print("CMakeLists.txt 를 찾을 수 없습니다.")
        return 1

    text = CMAKE.read_text(encoding="utf-8")
    lists = parse_lists(text)

    refs = set()
    for _target, src in re.findall(r"add_executable\(\s*(\S+)\s+([^)\s]+)\s*\)", text):
        placeholders = re.findall(r"\$\{([A-Za-z_][A-Za-z0-9_]*)\}", src)

        if not placeholders:
            refs.add(src)
            continue

        for var in placeholders:
            list_name = loop_source(text, var)
            if list_name is None:
                print("  ERROR  ${{{}}} 가 어느 목록을 도는지 찾지 못했습니다: {}".format(var, src))
                return 1
            if list_name not in lists:
                print("  ERROR  set({}) 정의가 없습니다: {}".format(list_name, src))
                return 1
            for value in lists[list_name]:
                refs.add(src.replace("${" + var + "}", value))

    if not refs:
        print("add_executable 을 찾지 못했습니다. CMakeLists 형식이 바뀌었는지 확인하세요.")
        return 1

    missing = []
    for src in sorted(refs):
        if Path(src).is_file():
            print("  ok      {}".format(src))
        else:
            print("  MISSING {}".format(src))
            missing.append(src)

    print("---")
    print("CMake 가 참조하는 소스 {}개, 없는 파일 {}개".format(len(refs), len(missing)))

    return 1 if missing else 0


if __name__ == "__main__":
    sys.exit(main())
