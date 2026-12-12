#!/usr/bin/env python3
import unittest
from pathlib import Path
from patch_sdk_hulk_world_stream_trace import INCLUDES, OLD_READ, NEW_READ as TRACE_READ, NEW_INCLUDES as TRACE_INCLUDES, apply_patch
from patch_sdk_hulk_city_distance import patch, READ_NEW, INCLUDE_NEW, CVAR_NEW, CITY_HEADER, READ

class TestCityDistance(unittest.TestCase):
    def test_original_read_path(self):
        original=INCLUDES+"\n"+OLD_READ
        trace, changed=apply_patch(original)
        self.assertTrue(changed)
        result, changed=patch(original)
        self.assertTrue(changed)
        self.assertEqual(patch(trace),(result,True))
        legacy=TRACE_INCLUDES.replace(INCLUDES,INCLUDES+CITY_HEADER).replace(
            'REXCVAR_DEFINE_BOOL(hulk_world_stream_trace, false, "Hulk",',
            CVAR_NEW+'REXCVAR_DEFINE_BOOL(hulk_world_stream_trace, false, "Hulk",')
        legacy+="\n"+TRACE_READ.replace(READ,READ_NEW)
        self.assertEqual(patch(legacy),(result,True))
        self.assertNotIn("hulk_world_stream_trace",result)
        self.assertNotIn("HULK/STREAM-LIFETIME",result)
        self.assertEqual(result.count("file_handle_->Read(byte_offset"),1)
        self.assertIn(READ_NEW,result)
        self.assertIn(INCLUDE_NEW,result)
        self.assertIn(CVAR_NEW,result)
        self.assertEqual(patch(result),(result,False))
        self.assertIn('buffer.first(*out_bytes_read)',result)
        self.assertIn('name=="QUICKDAT.ARC"',result)
        self.assertIn('name=="OBJECTS.ARC"',result)
        self.assertIn('ApplySkyFogToRead',result)
        self.assertIn('ApplyLodToRead',result)
        self.assertIn('logged[index].exchange(scale_bits',result)
        self.assertIn('record=hulk::city::kLodRecords[index]',result)
        self.assertEqual(result.count('hulk::city::ReadOriginalRecord(returned,byte_offset,'),3)
        self.assertIn('return file_handle_->Read(offset,bytes,size,read);',result)
        self.assertIn('hulk::city::kLevelsOffset,original,read_original',result)
        self.assertIn('hulk::city::kSkyOffset,original,read_original',result)
        self.assertIn('record.offset,std::span<uint8_t>(original.data(),record.size),read_original',result)
    def test_user_controls_match_verified_patch_scope(self):
        root=Path(__file__).resolve().parents[1]
        rows=(root/"native_port/src/native_pc_menu_rows.h").read_text(encoding="utf-8")
        config=(root/"native_port/incredible_hulk.toml").read_text(encoding="utf-8")
        self.assertIn('{"City camera far clip (restart)","hulk_city_far_plane"',rows)
        self.assertIn('{"City zone buffer (restart)","hulk_city_zone_buffer"',rows)
        self.assertIn('{"City-block + rooftop LOD x5 (3 records; restart)","hulk_city_lod_multiplier"',rows)
        self.assertIn('{"Atmosphere fog range (not geometry)","hulk_original_fog_distance_multiplier"',rows)
        self.assertIn("REXCVAR_DEFINE_DOUBLE(hulk_city_far_plane, 10000.0",CVAR_NEW)
        self.assertIn("REXCVAR_DEFINE_DOUBLE(hulk_city_zone_buffer, 750.0",CVAR_NEW)
        self.assertIn("REXCVAR_DEFINE_DOUBLE(hulk_city_lod_multiplier, 5.0",CVAR_NEW)
        self.assertEqual(config.count("hulk_city_far_plane ="),1)
        self.assertEqual(config.count("hulk_city_zone_buffer ="),1)
        self.assertEqual(config.count("hulk_city_lod_multiplier ="),1)
        self.assertIn("hulk_city_far_plane = 10000.0",config)
        self.assertIn("hulk_city_zone_buffer = 750.0",config)
        self.assertIn("hulk_city_lod_multiplier = 5.0",config)
        self.assertIn("three fingerprinted city/roof records",config)

    def test_reject_partial(self):
        with self.assertRaises(ValueError):
            patch(INCLUDE_NEW)
        with self.assertRaises(ValueError):
            patch(INCLUDES+"\n"+OLD_READ+"\nHULK/CITY-DISTANCE")
        with self.assertRaises(ValueError):
            patch(INCLUDES+"\n"+OLD_READ+"\nhulk_world_stream_trace")

if __name__=="__main__":
    unittest.main()
