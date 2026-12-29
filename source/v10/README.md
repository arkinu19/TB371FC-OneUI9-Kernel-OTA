# TB371FC OneUI9-Optimized Kernel v10 · 전체 커널 소스

커널 v10(Nonroot #109, KernelSU Next #110)을 빌드한 전체 소스입니다. Linux 4.19.325 기반이며, 두 종류는 같은 소스에 설정만 다르게 적용해 빌드합니다. V9 커널 소스에 절전·터치·디스플레이 변경, CIFS 클라이언트, ksmbd SMB 서버, V10 릴리스용 ABI·attestation 초기화 변경을 적용한 트리입니다.

설치 파일과 패치노트는 [커널 V10 릴리스](https://github.com/arkinu19/TB371FC-OneUI9-Kernel-OTA/releases/tag/kernel-ota-23)에 있습니다. R14.2 ROM과 함께 공개된 #109·#110과 같은 소스입니다.

## 구성

| 경로 | 내용 |
| --- | --- |
| `kernel/` | 전체 커널 소스. KernelSU Next, Qualcomm techpack, ksmbd(소스·문서 73개 파일. 원본 `port/ksmbd`의 `.github` 워크플로 1개는 커널 `.gitignore`가 제외), V10 ABI·attestation 코드 포함 |
| `config-109-nonroot` | Nonroot #109 설정 |
| `config-110-ksunext` | KernelSU Next #110 설정 |
| `build.sh` | `Image` 빌드 스크립트 |
| `certs/` | 모듈 서명 확인용 공개 인증서와 인증서 생성 설정. 개인 키는 없습니다 |
| `v10.patch` | V9 소스에서 V10으로 바뀐 텍스트 변경분입니다. `kernel/`에는 이미 적용되어 있습니다. 바이너리 `fs/tbntfs.img`는 patch에 본문이 없고 `kernel/`에 포함되어 있습니다 |

## V9에서 바뀐 범위

- `v10.diff`의 6개 파일: `drivers/input/touchscreen/nt36532/nt36xxx.h`, `nt36xxx_fw_update.c`, `nt36xxx.c`, `techpack/display/msm/dsi/dsi_panel.c`, `drivers/cpufreq/cpu-boost.c`, `techpack/display/msm/sde/sde_kms.c`
- ksmbd: `fs/ksmbd/` 73개 파일 추가(`.github` 워크플로 제외), `fs/Kconfig`·`fs/Makefile` 연결. 4.19 호환 수정은 `fs/ksmbd/tb419.h`의 radix-tree `tb_map`과 connection·session·SMB2·netlink·VFS 변경에 들어 있습니다
- 플랫폼 초기화: `fs/tbntfs.c`, `fs/tb141_pins.h`, `fs/tbntfs.img`가 V10 릴리스 식별자(수령 버전 39, 릴리스·앱 코드 39/143, V10 가드·토큰)로 갱신되었습니다
- 커널 설정: V9 대비 `CONFIG_CIFS=y`, `CONFIG_CRYPTO_MD4=y`, `CONFIG_SMB_SERVER=y`, `CONFIG_SMB_SERVER_CHECK_CAP_NET_ADMIN=y`가 켜지고 `CONFIG_SMB_INSECURE_SERVER`, `CONFIG_SMB_SERVER_SMBDIRECT`, `CONFIG_CIFS_ALLOW_INSECURE_LEGACY`는 꺼져 있습니다

## 빌드

대소문자를 구분하는 Linux 파일 시스템이 필요합니다. Windows 폴더에 바로 받으면 이름의 대소문자만 다른 파일이나 `aux.c` 같은 경로가 서로 덮어쓰거나 만들어지지 않을 수 있습니다.

- Android Clang 11.0.2 (`r383902b`, 빌드 6573524)
- Android GCC 4.9 `aarch64-linux-android-`, `arm-linux-androideabi-` (binutils 2.27)

```sh
export CLANG=/path/to/clang GCC64=/path/to/gcc64 GCC32=/path/to/gcc32
./build.sh nonroot    # #109
./build.sh ksunext    # #110
```

결과는 `out-<종류>/arch/arm64/boot/Image`에 생깁니다. 설치용 boot 이미지로 묶거나 서명하는 과정은 포함하지 않습니다.

모듈 서명용 개인 키가 없으므로 이 소스로 새로 만든 커널 모듈은 이 커널에서 불러올 수 없습니다. 직접 만든 모듈을 쓰려면 자신의 키로 바꾸세요. 그러면 `certs/`의 인증서로 서명된 기존 모듈은 불러오지 못할 수 있습니다.

## 확인한 범위

- `kernel/`은 R14.2 #109·#110을 빌드한 최종 소스 트리에서 가져왔습니다. 이 저장소에서 다시 빌드해 배포본과 비교하지는 않았으며, 빌드 경로와 시각에 따라 직접 빌드한 `Image`의 SHA-256은 아래 값과 다를 수 있습니다.
- V9 소스와의 차이는 `v10.patch`와 `fs/ksmbd/` 폴더, 바이너리 `fs/tbntfs.img`에 있습니다. `v10.patch`에는 기존 소스에서 바뀐 텍스트 파일 10개와 새 `fs/ksmbd` 파일이 들어갑니다.
- 커널 모듈 심볼 13,593개를 R22 기준과 대조해 모듈 참조 영향 0건을 확인했고, BTF 검증과 AVB 쌍 10개·R13 체인 4개 검사를 통과했습니다.
- VM 시험에서 두 변형 모두 SMB3.11·NTLMSSP·UTF-8 2MiB 쓰기·동기화·마운트 해제·재마운트·읽기·삭제와 3회 재시작을 통과했습니다. 실제 삼성 기기 두 대 사이의 저장공간 공유 승인 화면과 공유 폴더 접근은 시험하지 않았습니다.
- R14.2 실기기 한 대에서 V9 #102 → V10 #110 → #109 → #110 전환, ARMv7 전용 앱 실행과 60개 항목 일치를 확인했습니다. V7·V8과 다른 기반의 직접 전환은 PC 시험 범위입니다.

| 배포한 빌드 | `Image` SHA-256 |
| --- | --- |
| Nonroot #109 | `a537f97e56aca6a8f1ac38c866cb023cb37c91588ca72ce2f3893b058e7a9f60` |
| KernelSU Next #110 | `165f0967d31ea9a53e130489713f2a74b359028abe98a856ce6f4edf35b15eea` |

## 출처와 라이선스

- 기반 소스: [bampudding/android_kernel_lenovo_tb371fc](https://github.com/bampudding/android_kernel_lenovo_tb371fc). 이 프로젝트가 만든 것이 아니며, V8·V9·V10에서 이 프로젝트의 수정을 더했습니다.
- KernelSU Next: [KernelSU-Next/KernelSU-Next](https://github.com/KernelSU-Next/KernelSU-Next) `e5f5ec998de88b9fc43c62cff8f7ae12d3f4800a`에서 `uapi/supercall.h`를 수정했습니다.
- ksmbd: `fs/ksmbd/README.md`와 각 파일의 SPDX·저작권 표기를 따릅니다. 4.19 적용을 위한 프로젝트 수정은 `fs/ksmbd/tb419.h` 등에 있습니다.
- Linux 커널은 [GPL-2.0](kernel/COPYING)을 따릅니다. 파일마다 별도 고지가 있으면 그 고지를 따릅니다.
