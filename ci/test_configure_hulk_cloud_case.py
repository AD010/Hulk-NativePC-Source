import unittest
from configure_hulk_cloud_case import configure
import tomllib

BASE='game_data_root = ""\nwindow_width = 0\nwindow_height = 0\nfullscreen = true\nhulk_eor_vulkan_replay = true\n'

class CloudCaseTest(unittest.TestCase):
    def test_two_aspects_and_newlines(self):
        for sep in ("\n", "\r\n"):
            for w,h in ((640,360),(640,400)):
                out=configure(BASE.replace("\n",sep),r'C:\Temp\Hulk "USA"',w,h)
                values=tomllib.loads(out)
                self.assertEqual(values,{"game_data_root":'C:/Temp/Hulk "USA"',"window_width":w,"window_height":h,"fullscreen":False,"hulk_eor_vulkan_replay":True})
    def test_reject_invalid_config(self):
        for base,w,h in ((BASE,720,480),(BASE.replace("window_width = 0","window_width = 1280"),640,400),(BASE.replace("fullscreen = true","fullscreen = false"),640,360),(BASE+'window_width = 0\n',640,360)):
            with self.assertRaises(ValueError):
                configure(base,"C:/Test",w,h)

if __name__ == "__main__":
    unittest.main()
