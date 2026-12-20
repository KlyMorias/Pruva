import zlib, random, struct, sys
rng=random.Random(440)
for data in [b'',b'ab',b'a'*3420,bytes(range(255))*700,('Pruva, Türkçe! '*2056).encode(),rng.randbytes(41000),rng.randbytes(3100)*29,b'xyyz'*90123]:
    for wbits in (15,31):
        for level,strategy in ((0,0),(1,0),(6,0),(9,zlib.Z_FIXED),(5,zlib.Z_HUFFMAN_ONLY)):
            c=zlib.compressobj(level,zlib.DEFLATED,wbits,8,strategy)
            input_data=c.compress(data)+c.flush()
            sys.stdout.buffer.write(struct.pack('<III',wbits==31,len(input_data),len(data))+input_data+data)
