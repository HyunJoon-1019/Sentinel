#!/usr/bin/env python3
"""Markdown 안의 상대 링크와 이미지가 실제 파일을 가리키는지 확인한다.

외부 URL(http, https, mailto)과 문서 내 앵커(#...)는 검사 대상이 아니다.
공개 저장소는 구현부를 뺀 상태로 배포되므로, 링크가 비공개 파일을 가리키면
이 검사에서 걸린다.
"""
import re
import sys
from pathlib import Path
from urllib.parse import unquote

# ![alt](path) 과 [text](path) 를 함께 잡는다. 제목이 붙은 형태
# [text](path "title") 도 경로까지만 가져온다.
LINK = re.compile(r"!?\[[^\]]*\]\(\s*([^)\s]+)")

SKIP_PREFIX = ("http://", "https://", "mailto:", "#", "tel:", "data:")


def main() -> int:
    root = Path(".").resolve()
    docs = sorted(p for p in root.rglob("*.md") if ".git" not in p.parts)

    if not docs:
        print("검사할 Markdown 문서가 없습니다.")
        return 1

    broken = []
    checked = 0

    for md in docs:
        text = md.read_text(encoding="utf-8")
        rel_md = md.relative_to(root).as_posix()

        for raw in LINK.findall(text):
            if raw.startswith(SKIP_PREFIX):
                continue

            # 앵커를 떼고 퍼센트 인코딩을 되돌린다
            target = unquote(raw.split("#", 1)[0])
            if not target:
                continue

            checked += 1
            if (md.parent / target).exists():
                print("  ok      {} -> {}".format(rel_md, raw))
            else:
                print("  BROKEN  {} -> {}".format(rel_md, raw))
                broken.append((rel_md, raw))

    print("---")
    print("문서 {}개, 검사한 링크 {}개, 깨진 링크 {}개".format(
        len(docs), checked, len(broken)))

    return 1 if broken else 0


if __name__ == "__main__":
    sys.exit(main())
