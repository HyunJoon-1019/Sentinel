// =========================================================================
//  Sentinel -- Crash Test: 리포트를 깨뜨릴 수 있는 문자가 섞인 이름
//
//  스레드 이름은 사용자가 정한다. 거기에 큰따옴표나 백슬래시가 들어가면
//  이스케이프를 거치지 않는 리포터는 출력이 그 자리에서 끊긴다.
//  JSON 은 파싱 불가가 되고, DOT 은 Graphviz 가 파일 전체를 거부한다.
//
//  이 테스트는 그 문자를 일부러 넣고 크래시시켜, 생성된 리포트가 여전히
//  유효한지 확인한다.
// =========================================================================
#define SENTINEL_IMPLEMENTATION
#define SENTINEL_TRACKING_MODE SENTINEL_MODE_FULL
#include <sentinel/sentinel.hpp>
#include <cstdio>

int main() {
    Sentinel::Config cfg;
    cfg.mode             = Sentinel::TrackingMode::Full;
    cfg.enableGuardPages = true;
    cfg.generateDot      = true;
    cfg.generateJson     = true;
    Sentinel::Init(cfg);

    // 큰따옴표 · 백슬래시 · 탭 · 중괄호 · 꺾쇠를 모두 넣는다
    Sentinel::SetThreadName("he said \"hi\"\\path\tTAB{}<>|");

    std::printf("[crash_hostile_names] thread name set with quotes and backslashes\n");
    std::fflush(stdout);

    int* p = new int(42);
    delete p;

    std::printf("[crash_hostile_names] accessing freed memory...\n");
    std::fflush(stdout);

    volatile int val = *p;
    std::printf("[crash_hostile_names] should not reach: val=%d\n", val);

    return 1;
}
