"""Linux, GCC C++20, libzstd-dev. Run with the path to the LFS graph."""
import pathlib
import shutil
import subprocess
import sys
import tempfile

here = pathlib.Path(__file__).resolve().parent
src = here.parents[1] / 'src'
with tempfile.TemporaryDirectory() as tmp:
    root = pathlib.Path(tmp)
    systems = root / 'game/systems'
    systems.mkdir(parents=True)
    for pattern in ('WikiShortestPath*', 'WikiLinkGraph.*', 'ContentFilter.h',
                    'WikiTitleLookup.h', 'DailyChallengeRules.h'):
        for file in (src / 'game/systems').glob(pattern):
            shutil.copy(file, systems)
    (root / 'core').mkdir()
    (root / 'core/Logger.h').write_text(
        '#pragma once\n#define LOG_INFO(...)\n#define LOG_ERROR(...)\n#define LOG_WARN(...)\n')
    (root / 'windows.h').touch()
    (root / 'compressapi.h').write_text("""
using DECOMPRESSOR_HANDLE = void*;
using SIZE_T = size_t;
#define COMPRESS_ALGORITHM_LZMS 5
inline bool CreateDecompressor(...) { return false; }
inline bool Decompress(...) { return false; }
inline void CloseDecompressor(...) {}
""")
    # DirectX を含まないよう、実際の候補型と反映メソッドのみを切り出す。
    scenes = src / 'game/scenes'
    planner = (scenes / 'HolePlacementPlanner.h').read_text(encoding='utf-8')
    loader = (scenes / 'WikiPageLoaderPath.cpp').read_text(encoding='utf-8')
    candidate = planner[planner.index('struct HolePlacementCandidate {'):]
    method = loader[loader.index('void WikiPageLoader::ApplyPathEvaluationResults('):]
    (root / 'stage.h').write_text(candidate[:candidate.index('};') + 2] + """
struct WikiPageLoader {
  std::vector<HolePlacementCandidate> m_buildHoleCandidates, m_buildMapHoleCandidates;
  void ApplyPathEvaluationResults(const std::vector<HolePlacementCandidate>&);
};
""" + method[:method.index('\n}') + 2], encoding='utf-8')
    unit = root / 'bench.cpp'
    unit.write_text('#include "GraphBench.cpp"\n' + ''.join(
        f'#include "game/systems/{f.name}"\n' for f in sorted(systems.glob('*.cpp'))))
    subprocess.run(['g++', '-std=c++20', '-O2', '-pthread', '-I', root, '-I', here,
                    unit, '-lzstd', '-o', root / 'bench'], check=True)
    subprocess.run([root / 'bench', sys.argv[1]], check=True)
