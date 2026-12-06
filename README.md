# Sentinel

[![Integrity](https://github.com/HyunJoon-1019/Sentinel/actions/workflows/integrity.yml/badge.svg)](https://github.com/HyunJoon-1019/Sentinel/actions/workflows/integrity.yml)

> **포트폴리오 공개 저장소** — 공개 API, 예제, 크래시 테스트, 실제 리포트 출력만 포함합니다.
> 구현부(`include/sentinel/detail/`)는 공개하지 않으므로 이 저장소만으로는 빌드되지 않습니다.
> 코드 리뷰나 상세 내용이 필요하시면 연락 주세요.

**C++ 크래시 포렌식 라이브러리** — Header-only, 설정 없이 바로 쓰는 Windows · macOS 크래시 분석기

메모리나 스레드 문제로 프로그램이 죽으면, Sentinel이 자동으로 상세 리포트를 남깁니다.

- **어느 스레드가** 왜 죽었는지
- **정확히 어떤 메모리 객체**가 원인인지
- **할당 → 해제 → 크래시** 전 과정의 스택 트레이스
- 크래시 순간의 **모든 스레드 스택** (죽은 스레드만이 아니라)
- **크로스 스레드 위반** — 한 스레드가 해제한 메모리를 다른 스레드가 아직 쓰고 있던 경우

## 빠른 시작

```cpp
// main.cpp — 이 한 줄이면 됩니다
#define SENTINEL_IMPLEMENTATION
#include <sentinel/sentinel.hpp>

int main() {
    // Sentinel 이 자동으로 초기화되어 모든 할당을 추적합니다.
    // 크래시가 발생하면 리포트가 자동 생성됩니다.
    // ...기존 코드...
}
```

---

## 리포트는 이렇게 나옵니다

아래는 [`tests/crash_tests/crash_use_after_free.cpp`](tests/crash_tests/crash_use_after_free.cpp) 를 실행해 **실제로 생성된 출력**입니다. 전문은 [`docs/sample-report.txt`](docs/sample-report.txt) 에 있습니다.

```
******************************************************************************
  DIAGNOSIS:  USE-AFTER-FREE: Access to freed memory
  EXCEPTION:  EXCEPTION_ACCESS_VIOLATION (0xC0000005)
  THREAD:     "UAF-Tester" (TID 21032)
  FAULT ADDR: 0x0000020948C82FFC (READ)
******************************************************************************

[CRASH STACKTRACE]
      #6  0x00007FF72B5F3C29  main  at <repo>\tests\crash_tests\crash_use_after_free.cpp:32

[MEMORY HEX DUMP]
  Address: 0x0000020948C82FFC
   -32: 41 74 6F 6D 69 63 5F 73  74 6F 72 61 67 65 3C 65  |Atomic_storage<e|
   -16: 6E 75 6D 20 53 65 6E 74  69 6E 65 6C 3A 3A 44 65  |num Sentinel::De|
  >>> : 74 61 69 6C 3A 3A 41 6C  6C 6F 63 53 74 61 74 65  |tail::AllocState|  <-- FAULT
   +16: 2C 31 3E 3A 3A 6C 6F 61  64 00 00 00 3E 00 25 11  |,1>::load...>.%.|
```

스택 트레이스만 주는 게 아니라 **크래시가 난 소스 라인을 짚고**, 폴트 주소 주변 메모리를 덤프해 문제 지점을 `<-- FAULT` 로 표시합니다.

### 메모리 생명주기 그래프

Graphviz DOT 그래프도 함께 생성합니다 ([`docs/memory-graph.dot`](docs/memory-graph.dot)). 같은 그래프를 옮기면 이렇습니다.

```mermaid
flowchart LR
    A["ALLOC · 4 bytes<br/>0x…C82FFC"] --> F["FREE<br/>lived 27µs"]
    F -- "dangling access" --> C["CRASH<br/>USE-AFTER-FREE"]
```

세 사건 모두 `TID 21032 "UAF-Tester"` 스레드에서 일어났습니다. 할당된 메모리가 27µs 살아 있다가 해제됐고, 그 뒤에 다시 읽혔습니다.

실제 이미지로 렌더링하려면 [`tools/render_dot.bat`](tools/render_dot.bat) 을 쓰면 됩니다 (Graphviz 필요).

---

## 기능

### 탐지하는 오류

| 오류 유형 | 탐지 방식 | 정확도 |
|---|---|---|
| Use-After-Free | 폴트 주소 → 해제된 AllocationRecord 역추적 | ⭐⭐⭐⭐⭐ |
| Double Free | 이미 해제된 레코드에 `operator delete` 재호출 감지 | ⭐⭐⭐⭐⭐ |
| NULL 역참조 | 폴트 주소 < 0x10000 | ⭐⭐⭐⭐⭐ |
| 버퍼 오버플로 | 가드 페이지(즉시) 또는 최근접 레코드 추정 | ⭐⭐⭐⭐ |
| 메모리 누수 | 프로세스 종료 시 미해제 할당 스캔 | ⭐⭐⭐⭐ |
| 스택 오버플로 | `EXCEPTION_STACK_OVERFLOW` 감지 | ⭐⭐⭐⭐ |
| 크로스 스레드 해제 | 할당 스레드 ≠ 해제 스레드 분석 | ⭐⭐⭐⭐ |
| 데드락 | 워치독 하트비트 타임아웃 | ⭐⭐⭐ |

### 리포트 형식

| 형식 | 파일 | 용도 |
|---|---|---|
| 텍스트 | `sentinel_crash_report.txt` | 사람이 읽는 용도 — 헥스 덤프, 이벤트 타임라인, 스레드별 통계 |
| JSON | `sentinel_crash_report.json` | CI/CD · 대시보드 연동 |
| Graphviz DOT | `sentinel_memory.dot` | 메모리 생명주기 시각화 |

### 성능 모드

추적 수준을 선택해 오버헤드를 조절합니다.

| 모드 | 스택 트레이스 | 오버헤드 |
|---|---|---|
| `Off` | 없음 | 약 1.0배 |
| `Lightweight` | 없음 (주소 · 크기 · 스레드만) | 약 1.1배 |
| `Sampled` | N번째 할당마다 | 약 2~5배 |
| `Full` | 모든 할당 | 약 20~50배 |

## 설정

```cpp
Sentinel::Config cfg;
cfg.mode             = Sentinel::TrackingMode::Full;
cfg.reportDir        = "./crash_reports";
cfg.enableGuardPages = true;   // 오버플로 즉시 탐지
cfg.watchdogTimeoutMs = 30000; // 30초 데드락 감지
cfg.generateDot      = true;
cfg.generateJson     = true;
Sentinel::Init(cfg);
```

## API

```cpp
// 스레드 이름 지정 (리포트에 그대로 표시됩니다)
Sentinel::SetThreadName("WorkerThread-1");

// 이름이 자동으로 붙는 스레드 래퍼
Sentinel::Thread worker("Physics", [&]() { /* ... */ });

// 사용자 체크포인트 (이벤트 타임라인에 기록)
SENTINEL_CHECKPOINT("entering critical section");

// 워치독 (데드락 감지)
Sentinel::StartWatchdog(30000);
Sentinel::MonitorThread();
Sentinel::Heartbeat();
```

공개 API 전문: [`include/sentinel/sentinel.hpp`](include/sentinel/sentinel.hpp)

---

## 테스트

크래시 유형마다 **고의로 해당 오류를 일으키는 실행 파일**을 따로 두고, 러너가 Sentinel이 올바른 진단을 내놓았는지 검증합니다.

```
=== Building Sentinel ===
  Build OK

=== Unit Tests ===
  [PASS] test_main (unit tests)

=== Crash Tests ===
  [PASS] crash_null_deref
  [PASS] crash_cross_thread_free
  [PASS] crash_buffer_overflow
  [PASS] crash_double_free
  [PASS] crash_stack_overflow
  [PASS] crash_use_after_free

=== Summary ===
  Total: 7  Passed: 7  Failed: 0
```

```bash
powershell -ExecutionPolicy Bypass -File run_tests.ps1
```

---

## 프로젝트 구조

```
Sentinel/
├── include/sentinel/
│   ├── sentinel.hpp                    # 공개 API              ← 공개
│   └── detail/                         # 구현부                ← 비공개
│       ├── platform.hpp                #   OS 추상화 + 헥스 덤프
│       ├── config.hpp                  #   설정 + TrackingMode
│       ├── safe_writer.hpp             #   async-signal-safe 라이터
│       ├── stack_trace.hpp             #   스택 캡처 + 심볼 해석
│       ├── allocation_table.hpp        #   lock-free 추적 테이블
│       ├── thread_tracker.hpp          #   스레드 레지스트리
│       ├── thread_dumper.hpp           #   전체 스레드 스택 덤프
│       ├── cross_thread_analyzer.hpp   #   크로스 스레드 위반 탐지
│       ├── event_store.hpp             #   링 버퍼 이벤트 타임라인
│       ├── report_text.hpp             #   텍스트 리포트
│       ├── report_dot.hpp              #   Graphviz DOT (스윔레인)
│       ├── report_json.hpp             #   JSON 리포트
│       ├── guard_page.hpp              #   OS 페이지 보호
│       ├── watchdog.hpp                #   데드락 워치독
│       └── crash_handler.hpp           #   SEH / 시그널 핸들러
├── tests/crash_tests/                  # 크래시 유형별 실행 파일
├── examples/
├── docs/                               # 실제 리포트 출력 샘플
└── tools/
```

설계에서 짚어둘 부분입니다.

- **async-signal-safe 라이터** — 크래시 핸들러 안에서는 `malloc` 도 `printf` 도 호출할 수 없습니다. 리포트 생성이 예외 핸들러 *내부에서* 돌아가기 때문에 `safe_writer.hpp` 를 따로 만들었습니다.
- **lock-free 할당 테이블** — 모든 `new`/`delete` 를 뮤텍스로 추적하면 프로그램 전체가 직렬화됩니다. 테이블을 lock-free 로 구현해 `Lightweight` 모드에서 오버헤드를 약 1.1배로 유지합니다.
- **가드 페이지** — 할당 바로 뒤에 매핑되지 않은 OS 페이지를 두어, 버퍼 오버플로를 사후 추정이 아니라 **쓰기가 일어난 그 순간** 잡습니다.

## 빌드

```bash
cmake -S . -B build -G "Visual Studio 17 2022" -A x64
cmake --build build --config Debug
```

## 라이선스

[LICENSE](LICENSE) 를 참고하세요 — 열람과 기술 검토는 허용하되, 사용 권한은 부여하지 않습니다.
