#pragma once
// Universal exposes only momentary look and zoom axes. Drop stale input on
// suspension, phone close, focus loss or a change back to the app grid.
namespace lens {
static void release() {
    if (cells) put(222,0);
}
static void tick(DWORD) {
    release();
    if (!cells || readSlot(Status)!=2 || !writable || !(flags & Player) ||
        !(flags & Phone) || uiBusy || vise.state.grid[0] || readSlot(Screen)==2 ||
        vise.state.call >= companion::Ringing || !foreground()) return;
    const auto seq=readSlot(212);
    if (!seq || (seq & 1) || readSlot(214)!=1 || GetTickCount()-readSlot(213)>140) return;
    int32_t axes[]={int32_t(readSlot(215)),int32_t(readSlot(216)),int32_t(readSlot(217))};
    if (seq!=readSlot(212)) return;
    // LOOK_LR, LOOK_UD, SNIPER_ZOOM from the Series 1.0.2.1 action table.
    constexpr unsigned ids[]={0xa987235f,0xd2047988,0x7abc6a66};
    for (unsigned i=0;i<3;i++)
        if (axes[i] && axes[i]>=-1000 && axes[i]<=1000)
            PAD::SET_CONTROL_VALUE_NEXT_FRAME(0,ids[i],axes[i]*.001f);
    put(222,1);
}
} // namespace lens
