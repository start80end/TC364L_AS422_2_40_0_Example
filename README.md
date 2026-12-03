# AURIX TC364L MCAL 스타터 / 종합 예제 (`AS422 V2.40.0`)

이 프로젝트는 Infineon **AURIX TC364L** 환경에서 **AUTOSAR MCAL(AS422 V2.40.0)**의 기본 초기화, GTM 기반 1ms 스케줄러 LED 제어, 그리고 **QSPI3 + DMA 비동기 방식의 TLE9263 SBC 제어**를 하나의 프로젝트에서 매크로 스위치로 통합 관리하는 베이스 예제입니다.

---

## 📋 기본 명세

| 항목 | 상세 내용 |
|---|---|
| **MCU** | Infineon AURIX **TC364L** (`SAK-TC364DP-64F300W`, TC1.6.2P) |
| **보드** | AURIX TC3X4 TriBoard V1.2 (+ TLE9263-3BQX EVB2) |
| **MCAL 버전** | Infineon MC-ISAR AS422 V2.40.0 (`Mcu` 20.40.1 패치 반영) |
| **Tresos 설정 경로** | `Config/tresos/TC364DP_LQFP` |
| **사용 MCAL 모듈** | `Mcu`, `Port`, `Dio`, `Gpt`, `Spi`, `Dma`, `Irq`, `McalLib`, `ResourceM` |
| **주요 앱 파일** | [App_Cfg.h](./App/Main/App_Cfg.h), [Cpu0_Main.c](./App/Main/Cpu0_Main.c), [TaskScheduler.c](./App/Main/TaskScheduler.c), [LedToggleTask.c](./App/01_Timer_LED/LedToggleTask.c), [Sbc_SPI_Control.c](./App/02_SPI_SBC/Sbc_SPI_Control.c) |
| **디버거 스크립트** | [basic_load.cmm](./basic_load.cmm) |

---

## 🌿 Git 저장소 및 브랜치 구성

이 폴더는 Git 저장소(`.git`)가 포함되어 있으며 SBC SPI 구현 방식에 따라 브랜치가 나뉘어 있습니다.

* **원격 저장소 (`origin`)**: `https://github.com/start80end/TC364L_AS422_2_40_0_Example.git`
* `main`: 기본 베이스라인
* `feature/sbc-spi-sync`: 동기식(Synchronous) SPI 기반 SBC 제어 버전
* `feature/sbc-spi-async` *(현재 체크아웃됨)*: QSPI3 + DMA 비동기식(Asynchronous) 상태 머신 기반 SBC 제어 버전

---

## 🧩 포함된 서브 예제 및 활성화 스위치 (`App/Main/App_Cfg.h`)

[App_Cfg.h](./App/Main/App_Cfg.h)의 매크로로 테스트할 기능을 선택합니다.

| 매크로 스위치 | 현재 값 | 기능 설명 | 상세 문서 |
|---|---:|---|---|
| `USE_EXAMPLE_TIMER_LED` | `1` | **GTM `TOM0` 1ms 틱 스케줄러 + LED 토글** (`P33.4` 100ms, `P33.5` 1000ms) | [App/01_Timer_LED/README.md](./App/01_Timer_LED/README.md) |
| `USE_EXAMPLE_SPI_SBC` | `1` | **QSPI3 + DMA Ch0/Ch1 비동기 TLE9263 SBC 제어** (`STM0` 폴링 타임스탬프 기반 상태 머신) | [App/02_SPI_SBC/README.md](./App/02_SPI_SBC/README.md) |
| `USE_EXAMPLE_ADC` | `0` | 예약됨 (미사용) | — |
| `USE_EXAMPLE_PWM` | `0` | 예약됨 (미사용) | — |
| `CURRENT_SBC_MODE` | `SBC_MODE_DEVELOPER` | 개발/디버그용 SBC 동작 모드 (`0`: Production, `1`: Developer) | [App/02_SPI_SBC/README.md](./App/02_SPI_SBC/README.md) |

---

## 📌 하드웨어 / 핀 매핑 요약

| 기능 | 핀 / 리소스 | 설정 요약 |
|---|---|---|
| **LED1** | `P33.4` | 100ms 주기 토글 (`TaskScheduler_100ms`) |
| **LED2** | `P33.5` | 1000ms 주기 토글 (`TaskScheduler_1000ms`) |
| **시스템 틱 타이머** | GTM `TOM0_CH0` (`Gpt`) | `CMU_FXCLK1 = 6.25 MHz`, `6250 ticks` = **1ms** 인터럽트 |
| **SPI (TLE9263 SBC)** | `QSPI3` + `DMA Ch0(TX)/Ch1(RX)` | `SCLK=P22.0`, `MRST=P22.1`, `MTSR=P22.2`, `CS=P22.3` (1 MHz, Mode 1, LSB-first, 16-bit) |
| **비차단 지연 타이머** | `STM0` (`MODULE_STM0.TIM0.U`) | `Sbc_SPI_Control.c` 내부 상태 머신 경과 시간 폴링용 (인터럽트 미사용) |

---

## 🔄 동작 흐름

1. **시스템 및 드라이버 초기화 (`core0_main`)**: `Mcu_Init` / PLL 락 / `Mcu_DistributePllClock` → `Port_Init` → `Spi_Init` / `Dma_Init` (DMA CH0/CH1 및 QSPI3 인터럽트 SRE 활성화) → `Gpt_Init` / `IrqGtm_Init` (`SRC_GTMTOM00`)
2. **스케줄러 및 SBC 초기화**: `TaskScheduler_Initialization(TASK_1000ms)`로 1ms GTM 틱 시작
3. **메인 루프 (`while (1)`)**:
   * `TaskScheduler_ActivateTask()` 실행 → 100ms(`LED1`), 1000ms(`LED2`) 토글
   * `Sbc_SPI_Test()` 비차단 상태 머신 실행 → 부팅 대기(1.5s) 후 Atomic Write(`0x20U`: Normal Mode + VCC3 ON) → 2초 후 VCC2 ON / VCC3 OFF 전환 테스트 수행

---

## 🧪 테스트 방법 및 확인 포인트

1. **빌드 및 TRACE32 로드**:
   * TASKING IDE에서 `Debug` 빌드 후 TRACE32에서 [basic_load.cmm](./basic_load.cmm) 실행 (`TC364DP` 플래시 다운로드 후 `core0_main` 정지, `SPI_Command` Watch 자동 등록)
2. **LED / 스케줄러 확인**:
   * `Go` 실행 후 보드의 `LED1`(`P33.4`) 100ms 점멸, `LED2`(`P33.5`) 1초 점멸 확인
   * Watch 창에서 `TaskControl.B.TickCount` 증가 확인
3. **TLE9263 SBC SPI 제어 확인**:
   * 실행 약 1.5초 후 `SBC_STATE_INIT` (`VCC3 ON` / `VCC2 OFF`) → 약 2초 후 `SBC_STATE_CMD2` (`VCC2 ON` / `VCC3 OFF`) 전환 확인
   * Watch 창에서 `s_testState`가 `SBC_STATE_DONE`에 도달하고 `g_SbcError.flippedBitsMask == 0`인지 확인

---

## 📂 폴더 구조

| 경로 | 설명 |
|---|---|
| `App/Main/` | 진입점(`Cpu0_Main.c`, `Cpu1_Main.c`), 스케줄러(`TaskScheduler.c/.h`), 전역 설정(`App_Cfg.h`) |
| `App/01_Timer_LED/` | GTM 타이머 기반 LED 토글 태스크 및 상세 README |
| `App/02_SPI_SBC/` | QSPI3/DMA 비동기 TLE9263/TLE94x1 SBC 제어 코드 및 상세 README |
| `Config/tresos/TC364DP_LQFP/` | EB Tresos 설정(`.xdm`) 및 생성 코드(`output/`) |
| `Mcal/ssc/`, `Drivers/` | MCAL 정적 소스 및 SFR/인프라 파일 |

> [!TIP]
> **STM0 Comparator 인터럽트** 방식의 순수 STM 타이머 예제가 필요하면 별도 예제 `TC364L_AS422_2_40_0_STM`를 참고하세요. (본 예제는 주기 스케줄러에 `GTM TOM0`을 사용하며 `STM0`는 폴링 타임스탬프로만 사용합니다.)
