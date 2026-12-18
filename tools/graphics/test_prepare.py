import tempfile
from pathlib import Path
import numpy as np
from astropy.io import fits
import prepare
from types import SimpleNamespace
import struct

def read(path):
    b=path.read_bytes()
    magic,w,h=struct.unpack("<4sII",b[:12])
    assert magic==b"UAF1"
    return np.frombuffer(b[12:],dtype="<f4").reshape(h,w,4)

with tempfile.TemporaryDirectory() as tmp:
    root=Path(tmp)
    y,x=np.mgrid[:48,:64]
    fits.writeto(root/"fixture.fits",np.asarray(10+np.sin(x*.2)+np.cos(y*.3),dtype=np.float32))
    prepare.observation(SimpleNamespace(fits=root/"fixture.fits",hdu=0,crop=None,source="synthetic test",instrument="SDO/HMI",credit="test",out=root))
    a=read(root/"photosphere.uaf").copy()
    assert a.shape==(96,128,4) and np.isfinite(a).all()
    prepare.exr_import(SimpleNamespace(exr=root/"photosphere.exr",out=root/"roundtrip.uaf"))
    assert np.array_equal(a,read(root/"roundtrip.uaf"))
    # Test HDR > 1 preservation independently of normalized browse images.
    import OpenEXR
    a[0,0,0]=4.
    with OpenEXR.File({"compression":OpenEXR.ZIP_COMPRESSION},{"RGBA":a.copy()}) as file:
        file.write(str(root/"hdr.exr"))
    prepare.exr_import(SimpleNamespace(exr=root/"hdr.exr",out=root/"hdr.uaf"))
    assert read(root/"hdr.uaf")[0,0,0]==4.
    prepare.lut(SimpleNamespace(config=Path("builtin"),input_space="Linear Rec.709 (sRGB)",display=None,view=None,out=root/"display-lut.uaf"))
    lut=read(root/"display-lut.uaf")
    assert lut.shape==(33,1089,4) and np.isfinite(lut).all() and lut[:,:,:3].max()>.5
    a=prepare.microtexture(256,42)
    assert a.shape==(256,256) and a.dtype==np.uint8 and a.std()>15
    assert np.array_equal(a,prepare.microtexture(256,42))
    assert not np.array_equal(a,prepare.microtexture(256,43))
    # Real finest-scale detail must not be a nearest-neighbor 2x upscale.
    assert np.mean(a[::2,::2]!=a[1::2,1::2])>.7
    prepare.bake_microtexture(SimpleNamespace(size=256,seed=42,out=root/"microstructure.uag"))
    payload=(root/"microstructure.uag").read_bytes()
    assert struct.unpack("<4sII",payload[:12])==(b"UAG1",256,256)
    assert payload[12:]==a.tobytes()
print("FITS / OpenEXR / OpenColorIO / microtexture asset tests passed")
