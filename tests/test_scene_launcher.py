import sys
import unittest
from pathlib import Path
sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'tools'))
from scene import command

class SceneTests(unittest.TestCase):
    def test_command(self):
        args = command({'model':'a path.glb','eye':[1,2,3],'target':[0,0,0], 'flags':['fxaa']}, 'renderer', False)
        self.assertIn('--camera-eye', args)
        self.assertTrue(args[1].endswith('a path.glb'))
        self.assertEqual(args[-1], '--fxaa')
    def test_ui(self):
        args = command({'model':'x', 'flags':['ui','ssr-temporal']}, 'renderer', False)
        self.assertIn('--ui', args)
        self.assertIn('--ssr-temporal', args)
    def test_invalid(self):
        for config in ({'model':'x','flags':['bad']}, {'model':'x','eye':[1,2]}, {'model':'x','exposure':float('nan')}, {'model':'x','unknown':1}):
            with self.assertRaises(ValueError):
                command(config,'renderer',False)

if __name__ == '__main__': unittest.main()
