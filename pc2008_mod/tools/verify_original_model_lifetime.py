import pathlib,hashlib,struct,sys
b=pathlib.Path(sys.argv[1]).read_bytes()
assert hashlib.sha256(b).hexdigest()=='6d71e479de73a5e3ee5f3a924ed2dc6f79aea9f0aac43b5984b1f77193d3b233'
def raw(a,n): return b[a-0x400e00:a-0x400e00+n]
pins=[(0x5b33d3,140,'023c2c7dd0953155eaa9674595016beef10917aaf1450ea67e9b3f00d2d921df'),(0x5b3317,89,'927dfea7227758d9998f8ac6275c40471f4945ea8839f024db9f99958f8b50dc'),(0x5b349e,9,'18c290730ecb5eec60c2d4ec6ddeaad964d8b1ed1ed14cde9411dd9e68fc9e16'),(0x5b34a7,40,'e4215056cc254c147ab1bea79a31a1ba5ea5c2c70b5d1ea3e8e8680ef92abcfa'),(0x5b3706,30,'b5e5c98d19cb00edb64068a9644a172fc961aea662e5e7d2797222c4de194ec4'),(0x583c94,361,'03332534ce5feb1dbfeec7e1a76af1dc8a39dac8f437818500d9ff28f0a301ba'),(0x5b3301,22,'c801e0573f51f887a2225890e07146422f6ecb3c44e7c98150925a804afe4efd')]
pins += [(0x5fcc80,55,'bc6b95973063dcd6517199bb787e411a796cd87c41ef58f909a513832dfda6fe'),(0x5fd600,78,'3a61338740bfaa2f421afa51c2a48e3722b4046a87507337a7215d7ad0a4ea8f'),(0x58379b,83,'ec4bbf63f97fe9b2cc3e24adf21d6b61b7326eeabb2674e72e780d4889e17fb4')]
for a,n,h in pins:assert hashlib.sha256(raw(a,n)).hexdigest()==h
assert raw(0x5b33f0,8)==bytes.fromhex('d07f00e81fffffff')
assert struct.unpack_from('<I',b,0x7fd094-0x7cc000+0x3cb200)[0]==0x5b3706
assert raw(0x583dc3,3)==bytes.fromhex('897008') and raw(0x583dcb,3)==bytes.fromhex('89780c')
# Census literal rel32 CALL/JMP encodings to the two routines; not a CFG proof.
text=b[0x200:0x3cb200];targets={0x5b3317,0x5b3706,0x5b33d3}
refs=[]
for i in range(len(text)-4):
 if text[i] in (0xe8,0xe9):
  dst=i+0x401005+struct.unpack_from('<i',text,i+1)[0]
  if dst in targets: refs.append((i+0x401000,dst))
assert refs==[(0x5b33f3,0x5b3317),(0x5b34a2,0x5b33d3),(0x5b34d2,0x5b33d3),(0x5b3714,0x5b3317)]
print('10 original code pins, cleanup block, loader slot, publication fields, 4 direct branch encodings verified')
