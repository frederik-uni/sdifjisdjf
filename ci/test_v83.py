import subprocess,tempfile,pathlib
root=pathlib.Path(__file__).resolve().parents[1]
with tempfile.TemporaryDirectory() as d:
 p=pathlib.Path(d)/'test.cpp';p.write_text('''#include "Color420.h"
#include <cassert>
int main(){std::vector<unsigned char> b(16),o;assert(phonevideo::convert420(b,2,2,o));assert(o.size()==6&&o[0]==16&&o[4]==128&&o[5]==128);std::fill(b.begin(),b.end(),255);assert(phonevideo::convert420(b,2,2,o)&&o[0]==235&&o[4]==128);assert(!phonevideo::convert420(b,3,2,o));assert(!phonevideo::convert420(b,4,4,o));}''');subprocess.run(['g++','-std=c++17','-I',str(root/'src'),str(p),'-o',d+'/test'],check=True);subprocess.run([d+'/test'],check=True)
print('v83 color conversion passed')
