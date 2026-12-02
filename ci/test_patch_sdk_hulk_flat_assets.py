#!/usr/bin/env python3
import unittest
import shutil
import subprocess
import tempfile
from pathlib import Path
from patch_sdk_hulk_flat_assets import INCLUDE, ANCHOR, MISSING, patch

class FlatAssets(unittest.TestCase):
    def test_patch(self):
        old=INCLUDE+"\n"+ANCHOR+MISSING+"  return nullptr;\n}\n"
        new,changed=patch(old)
        self.assertTrue(changed)
        self.assertEqual(patch(new),(new,False))
        self.assertIn("read_only_",new)
        self.assertIn("return ResolvePath(*mapped);",new)
        self.assertIn("FindOriginalIntroMovieAlias(host_path_, path)",new)
        with self.assertRaises(ValueError): patch(ANCHOR)
    @unittest.skipUnless(shutil.which("clang++") or shutil.which("g++"),"C++ compiler unavailable")
    def test_real_path_helper(self):
        header=Path(__file__).resolve().parents[1]/"native_port/src/native_flat_asset_path.h"
        cpp=r'''
#include "native_flat_asset_path.h"
#include <cassert>
int main(int argc,char** argv){
  using namespace hulk::assets;
  assert(argc==2);
  const auto root=std::filesystem::path(argv[1]);
  assert(IntroMovieName("data/xenon/movies/sega.usm")=="SEGA.USM");
  assert(!IntroMovieName("data/xenon/movies/../SEGA.USM"));
  assert(!IntroMovieName("data/xenon/movies/LEVEL.USM"));
  assert(!FindOriginalIntroMovieAlias(root,"data/xenon/movies/sega.usm"));
  std::filesystem::create_directories(root/"MOVIES");
  auto write=[](const std::filesystem::path& file,bool valid){
    std::ofstream out(file,std::ios::binary);
    out.write(valid?"CRID":"FAKE",4);
    std::array<char,32> bytes{};out.write(bytes.data(),bytes.size());
  };
  write(root/"MOVIES"/"SEGA.USM",false);
  assert(!FindOriginalIntroMovieAlias(root,"DATA/XENON/MOVIES/SEGA.USM"));
  write(root/"MOVIES"/"SEGA.USM",true);
  assert(FindOriginalIntroMovieAlias(root,"DATA/XENON/MOVIES/SEGA.USM")==R"(MOVIES\SEGA.USM)");
  std::filesystem::create_directories(root/"DATA"/"MOVIES");
  write(root/"DATA"/"MOVIES"/"SEGA.USM",true);
  assert(!FindOriginalIntroMovieAlias(root,"DATA/XENON/MOVIES/SEGA.USM"));
  assert(FlatAssetPath(R"(\DATA\XENON\MODELS.ARC)","Data")==R"(Data\MODELS.ARC)");
  assert(FlatAssetPath("data/xenon/USENGLISH/INDEX.IND","Assets")==R"(Assets\USENGLISH\INDEX.IND)");
  assert(FlatAssetPath("DATA/XENON","Data")=="Data");
  assert(!FlatAssetPath("DATA/XENON2/MODELS.ARC","Data"));
  assert(!FlatAssetPath("DATA/XENON/../HULK.SAV","Data"));
  assert(!FlatAssetPath("DATA/XENON/C:/bad","Data"));
  assert(!FlatAssetPath("DATA/XENON/file",""));
  assert(!FlatAssetPath("DATA/XENON/file","../Data"));
  assert(!FlatAssetPath("Data/MODELS.ARC","Data"));
}
'''
        with tempfile.TemporaryDirectory() as tmp:
            root=Path(tmp);src=root/"test.cpp";exe=root/"test.exe"
            src.write_text(cpp,encoding="utf-8")
            subprocess.run([shutil.which("clang++") or shutil.which("g++"),"-std=c++20","-I",str(header.parent),str(src),"-o",str(exe)],check=True)
            subprocess.run([str(exe),str(root)],check=True)

if __name__=="__main__": unittest.main()
