# TB371FC OneUI9-Optimized Kernel v12 · 전체 커널 소스

커널 v12(Nonroot #123, KernelSU Next #124)를 빌드한 전체 소스입니다. Linux 4.19.325 기반이며, 두 종류는 같은 소스에 설정만 다르게 적용해 빌드합니다. V10 커널 소스에 V11(CPU/GPU/스케줄러/플래시 안정화) 및 V12(부팅 시 OTA 시스템 파일 적용·사전 검증 순서 수정) 변경을 적용한 트리입니다.

설치 파일과 패치노트는 [커널 V12 릴리스](https://github.com/arkinu19/TB371FC-OneUI9-Kernel-OTA/releases/tag/kernel-ota-45)에 있습니다. R15.1 ROM과 함께 공개된 #123·#124와 같은 소스입니다.

## 구성

| 경로 | 내용 |
| --- | --- |
| kernel/ | 전체 커널 소스. KernelSU Next, Qualcomm techpack, ksmbd, V11·V12 변경 코드 포함 |
| config-123-nonroot | Nonroot #123 설정 |
| config-124-ksunext | KernelSU Next #124 설정 |
| uild.sh | Image 빌드 스크립트 |
| certs/ | 모듈 서명 확인용 공개 인증서와 인증서 생성 설정. 개인 키는 없습니다 |
| 12.patch | V10 소스에서 V12로 바뀐 텍스트 변경분입니다. kernel/에는 이미 적용되어 있습니다. 바이너리 s/tbntfs.img는 patch에 본문이 없고 kernel/에 포함되어 있습니다 |

## V10에서 바뀐 범위

- CPU·GPU·스케줄러·플래시 변경: drivers/cpufreq/cpu-boost.c, drivers/devfreq/governor_msm_adreno_tz.c, drivers/gpu/msm/kgsl_pwrscale.c, drivers/leds/leds-qpnp-flash-v2.c, kernel/sched/walt.c
- 부팅 초기화 및 플랫폼 식별자: s/tbntfs.c, s/tb141_pins.h, s/tbntfs.img가 R15.1 / V12(OTA 시스템 파일 적용 및 사전 검증이 Android 실행 환경 초기화·캐시 검사보다 먼저 완료되도록 수정) 기준으로 갱신되었습니다
- 커널 설정: config-123-nonroot와 config-124-ksunext는 각각 V10의 config-109-nonroot, config-110-ksunext와 동일합니다

## 빌드

대소문자를 구분하는 Linux 파일 시스템이 필요합니다. Windows 폴더에 바로 받으면 이름의 대소문자만 다른 파일이나 ux.c 같은 경로가 서로 덮어쓰거나 만들어지지 않을 수 있습니다.

- Android Clang 11.0.2 (
383902b, 빌드 6573524)
- Android GCC 4.9 arch64-linux-android-, rm-linux-androideabi- (binutils 2.27)

`sh
export CLANG=/path/to/clang GCC64=/path/to/gcc64 GCC32=/path/to/gcc32
./build.sh nonroot    # #123
./build.sh ksunext    # #124
`

결과는 out-<종류>/arch/arm64/boot/Image에 생깁니다. 설치용 boot 이미지로 묶거나 서명하는 과정은 포함하지 않습니다.

모듈 서명용 개인 키가 없으므로 이 소스로 새로 만든 커널 모듈은 이 커널에서 불러올 수 없습니다. 직접 만든 모듈을 쓰려면 자신의 키로 바꾸세요. 그러면 certs/의 인증서로 서명된 기존 모듈은 불러오지 못할 수 있습니다.

## 확인한 범위

- kernel/은 R15.1 #123·#124를 빌드한 최종 소스 트리에서 가져왔습니다. 이 저장소에서 다시 빌드해 배포본과 비교하지는 않았으며, 빌드 경로와 시각에 따라 직접 빌드한 Image의 SHA-256은 아래 값과 다를 수 있습니다.
- V10 소스와의 차이는 12.patch(텍스트 파일 7개)와 바이너리 s/tbntfs.img에 있습니다.

| 배포한 빌드 | Image SHA-256 |
| --- | --- |
| Nonroot #123 | 7607c5e9d84bf7d637cd552020064c95e9f79bd47d320d2a13d171d47462f304 |
| KernelSU Next #124 | 95b1faca2ef83d1cb2fc573da8f4b4256be2499e40afd3db40911b66537151e9 |

## 출처와 라이선스

- 기반 소스: [bampudding/android_kernel_lenovo_tb371fc](https://github.com/bampudding/android_kernel_lenovo_tb371fc). 이 프로젝트가 만든 것이 아니며, V8·V9·V10·V11·V12에서 이 프로젝트의 수정을 더했습니다.
- KernelSU Next: [KernelSU-Next/KernelSU-Next](https://github.com/KernelSU-Next/KernelSU-Next) e5f5ec998de88b9fc43c62cff8f7ae12d3f4800a에서 uapi/supercall.h를 수정했습니다.
- ksmbd: s/ksmbd/README.md와 각 파일의 SPDX·저작권 표기를 따릅니다. 4.19 적용을 위한 프로젝트 수정은 s/ksmbd/tb419.h 등에 있습니다.
- Linux 커널은 [GPL-2.0](kernel/COPYING)을 따릅니다. 파일마다 별도 고지가 있으면 그 고지를 따릅니다.
