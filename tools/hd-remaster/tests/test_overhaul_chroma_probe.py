"""Synthetic controls: correspondence, ambiguity, and real-detail vetoes."""
from pathlib import Path
import sys
import unittest

import numpy as np
from PIL import Image

sys.path.insert(0,str(Path(__file__).resolve().parents[1]/"overhaul"))
import coverage_chroma_probe as probe
import retouch
import textures


def source_fixture(w=96,h=96,repeat=False,alpha=False,blocks=False):
    rng=np.random.default_rng(1987)
    if repeat:
        red=np.broadcast_to(np.tile([60,196,74,212],w//4),(h,w))
    elif blocks:
        red=np.repeat(np.repeat(rng.integers(55,201,size=(h//4,w//4)),4,axis=0),4,axis=1)
    else:
        red=rng.integers(40,217,size=(h,w))
    blue=np.full((h,w),128)
    green=np.rint((128000-299*red-114*blue)/587).astype(np.int16)
    rgb=np.stack((red,green,blue),axis=2).astype(np.uint8)
    if alpha:
        a=np.full((h,w),255,np.uint8)
        a[:5,:]=0
        return Image.fromarray(np.dstack((rgb,a)))
    return Image.fromarray(rgb)


def guide_fixture(source, shift=0, detail=True):
    im=source.convert("RGB")
    rgb=np.asarray(im).astype(np.int16)
    rgb=np.repeat(np.repeat(np.roll(rgb,shift,axis=1),4,axis=0),4,axis=1)
    if detail:
        y,x=np.indices(rgb.shape[:2])
        residual=np.where(((x % 4) < 2) ^ ((y % 4) < 2),14,-14)
        rgb+=residual[:,:,None]
    return Image.fromarray(rgb.clip(0,255).astype(np.uint8))


class ProbeContracts(unittest.TestCase):
    def test_luma_flat_source_uses_only_color_for_alignment(self):
        src=source_fixture()
        g=guide_fixture(src,shift=1)
        mask=np.ones((src.height,src.width),dtype=bool)
        self.assertLess(float(retouch._luma(src).std()),1.0)
        self.assertFalse(retouch.register(src,g,mask)[3])
        result=probe.register(src,g,mask)
        self.assertGreaterEqual(len(result.scores),10)
        self.assertTrue(np.all(result.x[result.strength>0]==1))
        self.assertGreaterEqual(min(result.scores),.32)

    def test_random_and_out_of_range_shift_fail_closed(self):
        src=source_fixture()
        mask=np.ones((src.height,src.width),dtype=bool)
        base=src.resize((384,384),Image.Resampling.BILINEAR)
        rng=np.random.default_rng(921)
        random=Image.fromarray(rng.integers(0,256,size=(384,384,3),dtype=np.uint8))
        for bad in (random,guide_fixture(src,shift=13)):
            with self.subTest(guide=bad),self.assertRaisesRegex(ValueError,"held-out"):
                probe.merge(src,base,bad,mask,4)

    def test_periodic_source_cannot_prove_which_repeat_registered(self):
        src=source_fixture(repeat=True)
        result=probe.register(src,guide_fixture(src),np.ones((96,96),dtype=bool))
        self.assertEqual(result.scores,[])
        self.assertGreater(result.source_eligible_tiles,0)

    def test_source_only_and_synthetic_enlargement_cannot_count(self):
        src=source_fixture()
        base=src.resize((384,384),Image.Resampling.BILINEAR)
        mask=np.ones((96,96),dtype=bool)
        self.assertTrue(probe.register(src,guide_fixture(src,detail=False),mask).scores)
        with self.assertRaisesRegex(ValueError,"no independent"):
            probe.merge(src,base,guide_fixture(src,detail=False),mask,4)
        with self.assertRaisesRegex(ValueError,"real guide"):
            probe.merge(src,base,None,mask,4)

    def test_alter_holdout_does_not_repick_channel_or_reuse_fit_pixels(self):
        src=source_fixture()
        guide=np.asarray(guide_fixture(src)).copy()
        # Test strips of the 24-pixel tiles are overwritten independently;
        # fitting rows are untouched. A protocol reusing fit rows as the
        # validation set would exhibit the same scores on both versions.
        a=probe.register(src,Image.fromarray(guide),np.ones((96,96),dtype=bool))
        rng=np.random.default_rng(37)
        for cut in (12,36,60,84):
            guide[cut*4:(cut+12)*4,:,:]=rng.integers(0,256,size=(48,384,3),dtype=np.uint8)
        b=probe.register(src,Image.fromarray(guide),np.ones((96,96),dtype=bool))
        self.assertEqual(a.source_eligible_tiles,b.source_eligible_tiles)
        self.assertGreaterEqual(len(a.scores),10)
        self.assertLess(len(b.scores),2)

    def test_effective_detail_keeps_alpha_chroma_mean_and_uv(self):
        src=source_fixture(alpha=True)
        base=src.resize((384,384),Image.Resampling.BILINEAR)
        generated=guide_fixture(src)
        visible=np.ones((96,96),dtype=bool)
        visible[23:27,5:51]=False
        out,metrics=probe.merge(src,base,generated,visible,4)
        new=np.asarray(out,dtype=np.int16)
        old=np.asarray(base,dtype=np.int16)
        difference=new-old
        self.assertFalse(metrics["production_counted"])
        self.assertGreater(np.count_nonzero(difference),32)
        self.assertFalse(np.any(difference[:,:,3]))
        self.assertFalse(np.any(difference[:20]))
        self.assertFalse(np.any(difference[23*4:27*4,5*4:51*4]))
        self.assertTrue(np.array_equal(difference[:,:,0],difference[:,:,1]))
        self.assertTrue(np.array_equal(difference[:,:,0],difference[:,:,2]))
        self.assertFalse(np.any(difference.reshape(96,4,96,4,4).sum(axis=(1,3))))
        raw=textures._encode(src,bytes(22),".ozt")
        # A severe native-frequency synthetic lattice remains a refusal at
        # the original production-scale color fidelity gate, despite UV fit.
        with self.assertRaisesRegex(ValueError,"color anchoring drifted"):
            probe.probe_codec(raw,".ozt",generated,visible,4)
        bounded=source_fixture(alpha=True,blocks=True)
        bounded_raw=textures._encode(bounded,bytes(22),".ozt")
        baked,measure=probe.probe_codec(bounded_raw,".ozt",guide_fixture(bounded),visible,4)
        self.assertFalse(measure["production_counted"])
        self.assertEqual(textures._decode(baked,".ozt").size,(384,384))
        self.assertLessEqual(measure["alpha_coverage_drift"],.65)


if __name__=="__main__":
    unittest.main()
