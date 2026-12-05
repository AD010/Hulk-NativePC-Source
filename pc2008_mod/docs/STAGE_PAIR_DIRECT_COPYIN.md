# Direct Data stage-pair candidate preparation

The existing direct-copyin staging tool now accepts --stage-pair pointing to
the four authenticated 181-record files (index.ind, MODELS.ARC, QUICKDAT.ARC,
HAVOKS.ARC). The other nine ARC inputs are taken from the existing Category 10
source directory. All thirteen files must match their independent pins, all
twelve ARC catalogs must match the final index, and all original PC IDs
remain present. Optional --owner-banks requires the exact WIR2/OWN4 pair,
requests observation-only capture, and never enables SM3 replacement.
Without that explicit option capture remains disabled. DirectDataGeneration
11 is experimental; default Category 10 behavior is unchanged. Staging
requires a separately built Win32 ASI candidate and does not modify the game.
This does not prove the compiled candidate contains the new capture code.

Actual local verification used the canonical index and ARC validator bodies
against the saved 181 index, original PC index and ten locally available
ARCs. All ten digest and catalog checks passed (including all three
modified ARCs); all 12 changed index groups preserve original IDs.
Census 2279 models, 2400 QuickDatas, 1746 Havoks, 1258 MOPPs, 370 particles,
122 skeletons, 2001 animations, 7305 textures, 995 datasets.
TEXTURES/DATASETS unchanged from Category 10; their saved split files were
not rematerialized in this pass. Seven isolated fixture staging tests
passed with mocked archive/module validation, including mixed overlay,
wrong base, wrong bank, missing overlay and wrong census rejection.
No full thirteen-file staging with a real compiled ASI, no Windows
compilation or gameplay validation. No changes to accepted resources,
manual Release workflow or 181/818 direct closure.
