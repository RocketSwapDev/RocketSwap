// Stands in for AMD's Single Pass Downsampler. FSR 3 only reads the first three levels here (RocketSwap doesn't use
// its automatic exposure), and the original needs features Direct3D 11 doesn't promise. One group turns 8x8 pixels into 4x4, 2x2 and 1.
groupshared FfxFloat32x4 spdOwn[4][4];

void SpdDownsample(FfxUInt32x2 group, FfxUInt32 index, FfxUInt32 mips, FfxUInt32 groups, FfxUInt32 slice, FfxUInt32x2 offset) {
    const FfxUInt32x2 at = FfxUInt32x2(index & 3, index >> 2);
    const FfxInt32x2 to = FfxInt32x2(group * 4 + at), from = to * 2;
    FfxFloat32x4 v = SpdReduce4(SpdLoadSourceImage(FfxFloat32x2(from), 0), SpdLoadSourceImage(FfxFloat32x2(from + FfxInt32x2(1, 0)), 0),
                                SpdLoadSourceImage(FfxFloat32x2(from + FfxInt32x2(0, 1)), 0), SpdLoadSourceImage(FfxFloat32x2(from + FfxInt32x2(1, 1)), 0));
    SpdStore(to, v, 0, 0);
    spdOwn[at.y][at.x] = v;
    GroupMemoryBarrierWithGroupSync();
    if (((at.x | at.y) & 1) == 0) {
        v = SpdReduce4(spdOwn[at.y][at.x], spdOwn[at.y][at.x + 1], spdOwn[at.y + 1][at.x], spdOwn[at.y + 1][at.x + 1]);
        SpdStore(to / 2, v, 1, 0);
        spdOwn[at.y][at.x] = v;
    }
    GroupMemoryBarrierWithGroupSync();
    if (index == 0) SpdStore(to / 4, SpdReduce4(spdOwn[0][0], spdOwn[0][2], spdOwn[2][0], spdOwn[2][2]), 2, 0);
}
