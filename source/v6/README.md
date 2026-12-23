# TB371FC OneUI9-Optimized Kernel v6 · 전체 커널 소스

커널 v6(Nonroot #60, KernelSU Next #61)을 빌드한 전체 소스입니다. Linux 4.19.157 기반이며, 두 종류는 같은 소스에 설정만 다르게 적용해 빌드합니다.

설치 파일과 패치노트는 [커널 v6 릴리스](https://github.com/arkinu19/TB371FC-OneUI9-Kernel-OTA/releases/tag/kernel-ota-14)에 있습니다.

## 구성

| 경로 | 내용 |
| --- | --- |
| `kernel/` | 전체 커널 소스. KernelSU Next와 Qualcomm techpack 포함 |
| `config-60-nonroot` | Nonroot #60 설정 |
| `config-61-ksunext` | KernelSU Next #61 설정 |
| `build.sh` | `Image` 빌드 스크립트 |
| `certs/` | 모듈 서명 확인용 공개 인증서와 인증서 생성 설정. 개인 키는 없습니다 |
| `v6.patch` | v5에서 v6로 바뀐 부분. `kernel/`에는 이미 적용되어 있습니다 |

## 빌드

대소문자를 구분하는 Linux 파일 시스템이 필요합니다. Windows 폴더에 바로 받으면 이름의 대소문자만 다른 파일이 서로 덮어씁니다.

- Android Clang 11.0.2 (`r383902b`, 빌드 6573524)
- Android GCC 4.9 `aarch64-linux-android-`, `arm-linux-androideabi-` (binutils 2.27)

```sh
export CLANG=/path/to/clang GCC64=/path/to/gcc64 GCC32=/path/to/gcc32
./build.sh nonroot    # #60
./build.sh ksunext    # #61
```

결과는 `out-<종류>/arch/arm64/boot/Image`에 생깁니다. 설치용 boot 이미지로 묶거나 서명하는 과정은 포함하지 않습니다.

모듈 서명용 개인 키가 없으므로 이 소스로 새로 만든 커널 모듈은 이 커널에서 불러올 수 없습니다. 직접 만든 모듈을 쓰려면 자신의 키로 바꾸세요. 그러면 `certs/`의 인증서로 서명된 기존 모듈은 불러오지 못할 수 있습니다.

## 확인한 범위

- 이 소스를 원래 빌드와 같은 경로에서 다시 빌드해 배포본의 빌드 결과와 비교했습니다. 컴파일된 파일(`.o`)은 Nonroot 3,733개, KernelSU Next 3,765개 가운데 `kernel/kheaders.o` 하나를 빼고 모두 같습니다. 이 파일에 압축되어 들어가는 커널 헤더도 내용은 모두 같습니다.
- 헤더 압축 파일의 바이트가 빌드할 때마다 달라질 수 있어, 직접 빌드한 `Image`의 SHA-256은 아래 값과 다를 수 있습니다. 빌드 경로가 달라도 바뀝니다.
- 다시 빌드한 커널은 태블릿에 설치하지 않았습니다. 아래 기기 시험은 배포한 빌드로 했습니다.
- 태블릿 한 대에서 #60과 #61의 부팅, Wi-Fi, microSD 쓰기, 충전 정지와 재개를 확인했습니다.
- PPS/PD 고속 충전, 카드 탈착, 장시간 사용은 시험하지 않았습니다.
- 배터리 온도에 따른 소프트웨어 충전 제한은 작동하지 않습니다. 하드웨어 온도 보호는 확인하지 않았습니다.

| 배포한 빌드 | `Image` SHA-256 |
| --- | --- |
| Nonroot #60 | `b8a2660b6af3fc4084971e693a0321edd218df3ed0bab8c4cad7e682cf1bf59d` |
| KernelSU Next #61 | `b7ccf1c4473babcc58e597224a636740cface8bc286f071f71b684aab1c21948` |

## 출처와 라이선스

- 기반 소스: [bampudding/android_kernel_lenovo_tb371fc](https://github.com/bampudding/android_kernel_lenovo_tb371fc). 이 프로젝트가 만든 것이 아니며, 여기에 이 프로젝트의 수정을 더했습니다. 실제로 사용한 것은 이 저장소가 공개되기 전의 스냅샷(`b1d4656796d7`)이라 현재 공개본과 일부 파일이 다릅니다. `kernel/README.md`와 `kernel/tb371fc-final/`은 기반 소스에 있던 문서와 도구이며, v6에 대한 설명이 아니고 v6 빌드에도 쓰지 않습니다.
- KernelSU Next: [KernelSU-Next/KernelSU-Next](https://github.com/KernelSU-Next/KernelSU-Next) `e5f5ec998de88b9fc43c62cff8f7ae12d3f4800a`에서 `uapi/supercall.h`를 수정했습니다.
- Linux 커널은 [GPL-2.0](kernel/COPYING)을 따릅니다. 파일마다 별도 고지가 있으면 그 고지를 따릅니다.
