# Example 02: SBC (TLE9263) Configuration via Asynchronous SPI

이 예제는 AURIX TC364 MCU와 TLE9263 SBC 간의 SPI 통신을 **비동기식(Asynchronous, Non-blocking)** 상태 머신 기반으로 제어하는 방법을 다룹니다. 특히 MCU와 SBC의 전원 인가 시점이 다른 환경에서의 안정적인 초기화와 통신 지연에 의한 시스템 행(Hang) 방지 로직을 포함합니다.

## 📋 프로젝트 기본 명세 (Specifications)
- **MCU**: Infineon AURIX TC364L (SAK-TC364DP-64F300W)
- **SBC Unit**: Infineon TLE9263-3BQX (SPI Control)
- **Board**: AURIX TC3X4 TriBoard V1.2 + TLE9263 Evaluation Kit EVB2
- **MCAL**: MC-ISAR AS422 V2.40.0
- **Configuration Tool**: EB Tresos 26.2.0
- **Compiler**: TASKING TriCore v6.3r1
- **Debugger**: TRACE32 / Lauterbach

---

## 1. 하드웨어 사양 (Hardware Specification)

| 항목 (Item) | 상세 내용 (Details) | 비고 (Remarks) |
| :--- | :--- | :--- |
| **Interface** | QSPI3 (Master) | Asynchronous Mode (Non-blocking) |
| **Frequency** | 1.0 MHz | SPI Clock |
| **SPI Mode** | Mode 1 (CPOL=0, CPHA=1) | |
| **Bit Order** | LSB First | SBC Protocol 핵심 사양 |
| **Frame Length** | 16-bit | 7-bit Addr + 1-bit R/W + 8-bit Data |

### 📍 핀 매핑 (Pin Mapping)
- **SCLK**: P22.0 (ALT3)
- **MRST**: P22.1 (Input)
- **MTSR**: P22.2 (ALT3)
- **CS**: P22.3 (SLS3, ALT3)
<img width="800" height="700" alt="image" src="https://github.com/user-attachments/assets/f95fa70e-8b3c-4c21-bff4-f1b87710b519" />

---

## 2. 핵심 설계 및 구동 원리 (Core Design & Architecture)

### 🔄 원자적 쓰기 전략 (Atomic Write Strategy)
- **Challenge**: 기존의 RMW(Read-Modify-Write) 방식은 비동기 통신 환경에서 읽기 오류 발생 시 레지스터 전체 값이 오염될 리스크가 있습니다.
- **Solution**: `Sbc_Init`의 복잡한 개별 비트 제어를 제거하고, `Sbc_WriteReg(SBC_M_S_CTRL, 0x20U)`와 같이 레지스터 전체를 한 번에 쓰는 **Atomic Write** 방식을 채택하여 전역 상태(Normal Mode, VCC2/3 설정)를 한 번에 확정합니다.

### ⚠️ TLE9263 Normal Mode 사양 발견
- **Technical Note**: TLE9263의 `M_S_CTRL` 레지스터에서 **Normal Mode 비트 패턴은 `00b`(Bits 7:6)**입니다. (타 제품군의 `10b`와 혼동 주의)
- **Result**: `0x20U` 명령 전송 시 `00`(Normal) + `1`(VCC3 ON) + `00`(VCC2 OFF) + `0`(VRT1)로 정확히 설정됩니다.

### 🔄 비차단형 상태 머신 (STM-based State Machine)
- `STM0` 타이머와 `Sbc_SPI_Test()` 상태 머신을 사용하여 대기 시간(부팅 1.5s, 명령 간 2s) 동안 CPU를 점유하지 않고 비동기적으로 시퀀스를 처리합니다.

### 🚀 DMA 기반 데이터 전송 (Direct Memory Access)
- **DMA Channel 0 (TX)** / **Channel 1 (RX)**를 QSPI3와 연동하여 CPU 개입 없이 데이터를 전송합니다.
- `Cpu0_Main.c`에서 **SRE(Service Request Enable)** 비트를 수동 활성화하여 하드웨어 요청이 DMA에 전달되도록 구현되었습니다.

---

## 3. 타임아웃 복구 로직 (Error Recovery)
- 비동기 전송 특성상 하드웨어 결함이나 인터럽트 누락으로 인해 `SPI_SEQ_PENDING` 상태가 무한 지속될 수 있습니다.
- 루프 내에 소프트웨어 타임아웃 카운터를 두어, 일정 시간 경과 시 `Spi_DeInit/Init`을 통해 드라이버를 강제 리셋하여 시스템 가용성을 유지합니다.

---

## 🚀 테스트 가이드 (Test Guide)

1. **빌드 및 다운로드**: `SBC_MODE_DEVELOPER` 모드로 빌드 후 타겟에 로드합니다.
2. **시퀀스 자동 실행**: `Go` 실행 후 약 1.5초(부팅 대기) 뒤 초기화(`0x20U`)가 수행됩니다.
3. **상태 모니터링**: 
    - `SBC_STATE_INIT`: VCC3 ON / VCC2 OFF 확인.
    - `SBC_STATE_CMD2`: 2초 후 VCC2 ON / VCC3 OFF 전환 확인.
4. **결과 확인**: `s_testState`가 `SBC_STATE_DONE`에 도달하고 `g_SbcError.flippedBitsMask`가 `0`인지 확인합니다.
