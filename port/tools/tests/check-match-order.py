"""Check match-order permutation and position bonuses without running the game."""
from pathlib import Path
from tempfile import TemporaryDirectory
import subprocess

source = Path(__file__).resolve().parents[2] / "src"
program = r"""
#include "universe_match_order_model.h"
#include <cassert>
#include <iostream>

int main(){
 using namespace svr2011;
 std::array<uint8_t,kUniversePpvMax> target{};
 constexpr std::array<uint8_t,12> order={0,2,3,4,5,6,7,8,9,10,11,1};
 assert(MatchOrderDestinations(order,target));
 assert(target[1]==11 && target[11]==10 && target[0]==0);
 constexpr std::array<uint8_t,3> duplicate={1,0,1};
 constexpr std::array<uint8_t,3> invalid={2,0,3};
 assert(!MatchOrderDestinations(duplicate,target));
 assert(!MatchOrderDestinations(invalid,target));
 assert(MatchOrderPositionFactor(MatchOrderShow::Minor,0,7)==100);
 assert(MatchOrderPositionFactor(MatchOrderShow::Major,2,7)==105);
 assert(MatchOrderPositionFactor(MatchOrderShow::Major,5,7)==110);
 assert(MatchOrderPositionFactor(MatchOrderShow::Major,6,7)==120);
 assert(MatchOrderPositionFactor(MatchOrderShow::Ppv,11,12)==140);
 assert(MatchOrderPositionFactor(MatchOrderShow::Minor,2,3)==110);
 assert(MatchOrderPositionFactor(MatchOrderShow::Ppv,0,1)==140);
 std::cout << "PASS: full-card permutation, invalid orders, and placement weights";
}
"""
with TemporaryDirectory(prefix="match-order-check-") as scratch:
    directory = Path(scratch)
    file = directory / "check.cpp"
    file.write_text(program, encoding="utf8")
    executable = directory / "check.exe"
    subprocess.run(
        ["cl", "/nologo", "/std:c++20", "/EHsc", f"/I{source}", str(file),
         f"/Fo:{directory / 'check.obj'}", f"/Fe:{executable}"],
        check=True,
    )
    subprocess.run([str(executable)], check=True)
