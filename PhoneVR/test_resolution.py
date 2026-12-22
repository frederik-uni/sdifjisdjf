import tempfile,unittest
from pathlib import Path
from apply_resolution import update,apply,resolution
class Tests(unittest.TestCase):
 def test_update(self):
  raw=';comment\r\n[Display]\r\niSize W=1920\r\niSize H=1080\r\nbFull Screen=1\r\niSize W=800\r\nfShadowDistance=4000\r\n[Other]\r\niSize W=55\r\n';new=update(raw,768,768)
  self.assertIn('iSize W=768\r\n',new);self.assertIn('iSize H=768\r\n',new);self.assertIn('bFull Screen=0\r\n',new);self.assertIn('bBorderless=1\r\n',new);self.assertIn('[Other]\r\niSize W=55',new);self.assertNotIn('iSize W=800',new);self.assertIn('fShadowDistance=4000',new);self.assertEqual(new,update(new,768,768))
 def test_backup(self):
  with tempfile.TemporaryDirectory() as d:
   p=Path(d)/'SkyrimPrefs.ini';raw='[Display]\r\niSize W=1920\r\n'.encode('utf-16');p.write_bytes(raw);b=apply(p,768,768);self.assertEqual(b.read_bytes(),raw);self.assertIn('iSize H=768',p.read_bytes().decode('utf-16'));self.assertIsNone(apply(p,768,768))
 def test_rectangular(self):
  self.assertEqual(resolution({'schema':2,'renderWidth':850,'renderHeight':720}),(850,720))
  for w,h in [(63,720),(850,2049),(True,720)]:
   with self.assertRaises(ValueError):resolution({'schema':2,'renderWidth':w,'renderHeight':h})
 def test_invalid(self):
  self.assertEqual(resolution({'schema':1,'renderWidth':768,'renderHeight':768}),(768,768))
  for w,h in [(1920,1080),(1,1),(769,769),('768','768'),(4096,4096)]:
   with self.assertRaises(ValueError):resolution({'schema':1,'renderWidth':w,'renderHeight':h})
  with self.assertRaises(ValueError):update('[Display]\n[Display]\n',768,768)
if __name__=='__main__':unittest.main()
