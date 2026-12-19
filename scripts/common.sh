# Shared by the scripts. MPLUS_WORK is where the other projects' sources and the builds go: several GB, on a case- and
# symlink-capable volume that Docker can mount. Default: work/ in this repository (ignored by Git).
set -euo pipefail
REPO=$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)
WORK=${MPLUS_WORK:-$REPO/work}
NI_REV=37877fba11a9b642ad07c415364d42f88e3e7d39
LINK_TAG=Link-5.0b4
VST3_TAG=v3.8.1_build_84
IMAGE=${MPLUS_IMAGE:-maschine-plus-sdk}
