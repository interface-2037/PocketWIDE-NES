#!/bin/sh
# build-3.0.sh VERSION: the same steps on Linux, with Quartus 21.1 in the raetro/quartus:21.1 docker image
# (what the cloud builds use). Installs nothing; the image must already be present.
set -e
V=${1:?usage: build-3.0.sh VERSION (e.g. 3.0.0-beta3)}
cd "$(dirname "$0")/.."
command -v python3 >/dev/null || { echo "MISSING: python3"; exit 2; }
command -v docker >/dev/null && docker image inspect raetro/quartus:21.1 >/dev/null 2>&1 || { echo "MISSING: docker with raetro/quartus:21.1"; exit 2; }
[ -d .github/workflows ] && { echo "STOP: .github/workflows exists"; exit 3; }
python3 tests/host/test_pwnes.py
command -v riscv64-unknown-elf-gcc >/dev/null && sh src/fw/build.sh || echo "note: no riscv gcc, using the map program in target/pocket"
rm -f projects/output_files/nes_pocket.sta.summary projects/output_files/nes_pocket.fit.summary
docker run --rm -v "$PWD":/build -w /build/projects raetro/quartus:21.1 quartus_sh --flow compile nes_pocket
cat projects/output_files/nes_pocket.fit.summary projects/output_files/nes_pocket.sta.summary
grep -q "Slack : -" projects/output_files/nes_pocket.sta.summary && { echo "STOP: negative slack, no zip"; exit 5; }
python3 tools/package_core.py projects/output_files/nes_pocket.rbf "$V" dist
