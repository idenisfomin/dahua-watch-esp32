"""H04 negative oracle, fixed expectations from precommitted contract."""
import sys,unittest,tempfile
from pathlib import Path
sys.path.insert(0,str(Path(__file__).resolve().parents[1]))
from validate_h04 import EXPECTED,H04Error,validate_text,validate_file

def joined(frames=EXPECTED):return "\n".join(frames)+"\n"

class H04OracleTests(unittest.TestCase):
    def reject(self,frames):
        with self.assertRaises(H04Error):
            validate_text(joined(frames))
    def test_success(self):validate_text(joined())
    def test_boot_noise(self):validate_text("ROM boot\n"+joined()+"other boot noise\n")
    def test_each_missing(self):
        for i in range(len(EXPECTED)):
            with self.subTest(i=i):self.reject(EXPECTED[:i]+EXPECTED[i+1:])
    def test_each_duplicate(self):
        for i in range(len(EXPECTED)):
            with self.subTest(i=i):self.reject(EXPECTED[:i]+[EXPECTED[i]]+EXPECTED[i:])
    def test_adjacent_swaps(self):
        for i in range(len(EXPECTED)-1):
            frames=EXPECTED[:]
            frames[i],frames[i+1]=frames[i+1],frames[i]
            with self.subTest(i=i):self.reject(frames)
    def test_wrong_wave_index(self):
        for i in range(2,10):
            frames=EXPECTED[:]; frames[i]=frames[i].replace(f"n={i-1}",f"n={i}")
            with self.subTest(i=i):self.reject(frames)
    def test_wave_wrong_count(self):
        for i in range(2,10):
            frames=EXPECTED[:];frames[i]=frames[i].replace(f"accepted={(i-1)*4}",f"accepted={(i-1)*4+1}")
            with self.subTest(i=i):self.reject(frames)
    def test_early_extra_reject(self):
        frames=EXPECTED[:];frames[6]=frames[6].replace("rejected=0","rejected=1")
        self.reject(frames)
    def test_dropped_callback(self):
        frames=EXPECTED[:];frames[7]=frames[7].replace("hits=24","hits=23")
        self.reject(frames)
    def test_unexpected_core_count(self):
        frames=EXPECTED[:];frames[1]=frames[1].replace("cores=2","cores=1")
        self.reject(frames)
    def test_wrong_producer_count(self):
        frames=EXPECTED[:];frames[1]=frames[1].replace("producers=4","producers=3")
        self.reject(frames)
    def test_late_not_blocked(self):
        frames=EXPECTED[:];frames[12]=frames[12].replace("status=blocked","status=ok")
        self.reject(frames)
    def test_zero_leases_not_proven(self):
        frames=EXPECTED[:];frames[11]=frames[11].replace("leases=0","leases=1")
        self.reject(frames)
    def test_incomplete_end(self):
        frames=EXPECTED[:];frames[-1]=frames[-1].replace("result=pass","result=fail")
        self.reject(frames)
    def test_hidden_extra_frame(self):
        with self.assertRaises(H04Error):
            validate_text(joined()+EXPECTED[0]+"\n")
    def test_bad_kv(self):
        for suffix in ("|oops","|hits=1","|extra=","|foo-bar=z"):
            frames=EXPECTED[:];frames[3]+=suffix
            with self.subTest(suffix=suffix):self.reject(frames)
    def test_oversize(self):
        frames=EXPECTED[:];frames[3]+="x"*300
        self.reject(frames)
    def test_file_bad_utf8(self):
        with tempfile.TemporaryDirectory() as d:
            p=Path(d)/"log";p.write_bytes(b"\xff")
            with self.assertRaises(UnicodeError):validate_file(p)
    def test_file_big(self):
        with tempfile.TemporaryDirectory() as d:
            p=Path(d)/"log";p.write_bytes(b"x"*65537)
            with self.assertRaises(H04Error):validate_file(p)
    def test_file_success(self):
        with tempfile.TemporaryDirectory() as d:
            p=Path(d)/"log";p.write_text(joined());validate_file(p)

if __name__=="__main__":unittest.main()
