# TB371FC OneUI9-Optimized Kernel v7 · 전체 커널 소스

커널 v7(Nonroot #64, KernelSU Next #65)을 빌드한 전체 소스입니다. Linux 4.19.157 기반이며, 두 종류는 같은 소스에 설정만 다르게 적용해 빌드합니다.

설치 파일과 패치노트는 [커널 v7 릴리스](https://github.com/arkinu19/TB371FC-OneUI9-Kernel-OTA/releases/tag/kernel-ota-16)에 있습니다.

## 구성

| 경로 | 내용 |
| --- | --- |
| `kernel/` | 전체 커널 소스. KernelSU Next와 Qualcomm techpack 포함 |
| `config-64-nonroot` | Nonroot #64 설정. v6과 같습니다 |
| `config-65-ksunext` | KernelSU Next #65 설정. v6과 같습니다 |
| `build.sh` | `Image` 빌드 스크립트 |
| `certs/` | 모듈 서명 확인용 공개 인증서와 인증서 생성 설정. 개인 키는 없습니다 |
| `v7.patch` | v6에서 v7로 바뀐 부분. `kernel/`에는 이미 적용되어 있습니다 |

## 빌드

대소문자를 구분하는 Linux 파일 시스템이 필요합니다. Windows 폴더에 바로 받으면 이름의 대소문자만 다른 파일이 서로 덮어씁니다.

- Android Clang 11.0.2 (`r383902b`, 빌드 6573524)
- Android GCC 4.9 `aarch64-linux-android-`, `arm-linux-androideabi-` (binutils 2.27)

```sh
export CLANG=/path/to/clang GCC64=/path/to/gcc64 GCC32=/path/to/gcc32
./build.sh nonroot    # #64
./build.sh ksunext    # #65
```

결과는 `out-<종류>/arch/arm64/boot/Image`에 생깁니다. 설치용 boot 이미지로 묶거나 서명하는 과정은 포함하지 않습니다.

모듈 서명용 개인 키가 없으므로 이 소스로 새로 만든 커널 모듈은 이 커널에서 불러올 수 없습니다. 직접 만든 모듈을 쓰려면 자신의 키로 바꾸세요. 그러면 `certs/`의 인증서로 서명된 기존 모듈은 불러오지 못할 수 있습니다.

## 확인한 범위

- `kernel/`은 [v6 소스](../v6/README.md)와 7개 파일만 다르며, 바뀐 내용은 모두 `v7.patch`에 있습니다. 7개 파일은 배포본을 빌드한 파일과 같습니다.
- 이 저장소의 소스로 다시 빌드해 배포본과 비교하지는 않았습니다. 빌드 경로와 시각에 따라 직접 빌드한 `Image`의 SHA-256은 아래 값과 다를 수 있습니다.
- #65는 태블릿 한 대에서 부팅, USB 5Gbps 연결과 200MB 파일 전송을 확인했습니다. #64는 PC 검사만 했고 태블릿에서 부팅하지 않았습니다.
- 144Hz 터치 수정은 같은 코드가 든 시험판 #63으로 확인했습니다.
- 태블릿에 USB 메모리 같은 장치를 연결했을 때의 속도는 시험하지 않았습니다.

| 배포한 빌드 | `Image` SHA-256 |
| --- | --- |
| Nonroot #64 | `cad45a1a060ee2dd80492324e19d18b4eac11e8a72e2621354c812d2c4a4123f` |
| KernelSU Next #65 | `a0790d8d420688a3a458738c15c83da8e523de59bc6114c79cd054b4a1536e56` |

## 출처와 라이선스

- 기반 소스: [bampudding/android_kernel_lenovo_tb371fc](https://github.com/bampudding/android_kernel_lenovo_tb371fc). 이 프로젝트가 만든 것이 아니며, 여기에 이 프로젝트의 수정을 더했습니다. 실제로 사용한 것은 이 저장소가 공개되기 전의 스냅샷(`b1d4656796d7`)이라 현재 공개본과 일부 파일이 다릅니다. `kernel/README.md`와 `kernel/tb371fc-final/`은 기반 소스에 있던 문서와 도구이며, v7에 대한 설명이 아니고 v7 빌드에도 쓰지 않습니다.
- KernelSU Next: [KernelSU-Next/KernelSU-Next](https://github.com/KernelSU-Next/KernelSU-Next) `e5f5ec998de88b9fc43c62cff8f7ae12d3f4800a`에서 `uapi/supercall.h`를 수정했습니다.
- Linux 커널은 [GPL-2.0](kernel/COPYING)을 따릅니다. 파일마다 별도 고지가 있으면 그 고지를 따릅니다.
