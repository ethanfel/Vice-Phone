#pragma once
// Only the script fiber touches game cameras. Slots 212..221 are one
// seqlocked, expiring pose. Movement never goes into the menu input FIFO.
namespace lens {
struct Input {
    unsigned mode = 0;
    float pan = 0, tilt = 0, zoom = 0, forward = 0, right = 0, lift = 0;
};
static int handle = 0;
static Vector3 pos{}, rot{}, origin{};
static float fov = 50;
static DWORD previous = 0;
static bool refused = false;
static bool validVector(Vector3 a) { return position(a) && std::isfinite(a.z) && std::abs(a.z) < 100000; }
static void release() {
    if (!handle)
        return;
    if (CAM::DOES_CAM_EXIST(handle)) {
        if (CAM::IS_CAM_RENDERING(handle))
            CAM::RENDER_SCRIPT_CAMS(FALSE, FALSE, 0, TRUE, FALSE, 0);
        CAM::DESTROY_CAM(handle, FALSE);
    }
    handle = 0;
    logLine("Vice Phone: free camera released");
}
static bool create() {
    constexpr uint64_t ids[] = {0xD81D29F467466460ULL, 0x1B6BD1B0CCD7EE98ULL, 0x2802AEBAB1981F49ULL,
                                0x89B028FBEAC52BA8ULL, 0x3AC92C60BBEA0759ULL, 0xB7CB1BED799F158EULL,
                                0xF467A691A6ACDFDFULL, 0xA7D6A859FDAD2D4AULL, 0x311391AF095691A5ULL,
                                0x611B6219061182BEULL, 0xF52878E69C20597EULL, 0x77262BD6D89991A6ULL};
    for (auto id : ids)
        if (!nativeExists(id))
            return false;
    if (!CAM::IS_GAMEPLAY_CAM_RENDERING())
        return false;
    pos = origin = CAM::GET_GAMEPLAY_CAM_COORD();
    rot = CAM::GET_GAMEPLAY_CAM_ROT(2);
    fov = CAM::GET_GAMEPLAY_CAM_FOV();
    if (!validVector(pos) || !validVector(rot) || !std::isfinite(fov) || fov < 5 || fov > 140)
        return false;
    rot.y = 0;
    int id = CAM::CREATE_CAMERA_WITH_PARAMS(inputHash("default_scripted_camera"), pos, rot, fov, TRUE, 2);
    if (id <= 0 || !CAM::DOES_CAM_EXIST(id))
        return false;
    handle = id;
    CAM::RENDER_SCRIPT_CAMS(TRUE, FALSE, 0, TRUE, FALSE, 0);
    logLine("Vice Phone: free camera active");
    return true;
}
static bool read(Input &v) {
    if (!cells || readSlot(Status) != 2 || !writable || !(flags & Player) || uiBusy)
        return false;
    const auto seq = readSlot(212);
    if (!seq || (seq & 1))
        return false;
    auto stamp = readSlot(213);
    auto age = GetTickCount() - stamp;
    v.mode = readSlot(214);
    if (!v.mode || v.mode > 3 || age > 500 || !foreground() || vise.state.call >= companion::Ringing)
        return false;
    if (v.mode == 3 && age > 140)
        v.mode = 1;
    float *out[] = {&v.pan, &v.tilt, &v.zoom, &v.forward, &v.right, &v.lift};
    for (unsigned i = 0; i < 6; i++) {
        const auto n = int32_t(readSlot(215 + i));
        if (n < -1000 || n > 1000)
            return false;
        *out[i] = age <= 140 ? float(n) * .001f : 0;
    }
    return readSlot(212) == seq;
}
static void tick(DWORD now) {
    float dt = std::min<DWORD>(now - previous, 60) * .001f;
    previous = now;
    Input v{};
    if (!read(v) && !read(v)) {
        release();
        if (cells)
            put(222, 0);
        return;
    }
    if (v.mode != 2) {
        refused = false;
        release();
        if (vise.state.grid[0]) {
            put(222, 4);
            return;
        }
        put(222, 1);
        // TrueKeys dump for 1.0.2.1: LOOK_LR, LOOK_UD and SNIPER_ZOOM.
        // Leave physical controls untouched when the remote stick is neutral.
        if (v.mode == 3)
            PAD::SET_CONTROL_VALUE_NEXT_FRAME(0, 0x5e2d66cd, 1.f);
        if (v.pan)
            PAD::SET_CONTROL_VALUE_NEXT_FRAME(0, 0xa987235f, v.pan);
        if (v.tilt)
            PAD::SET_CONTROL_VALUE_NEXT_FRAME(0, 0xd2047988, v.tilt);
        if (v.zoom)
            PAD::SET_CONTROL_VALUE_NEXT_FRAME(0, 0x7abc6a66, v.zoom);
        return;
    }
    if ((flags & Phone) || refused || (!handle && !create()) || !CAM::DOES_CAM_EXIST(handle)) {
        release();
        refused = true;
        put(222, 3);
        return;
    }
    put(222, 2);
    rot.z = std::remainder(rot.z - v.pan * 115 * dt, 360.f);
    rot.x = std::clamp(rot.x - v.tilt * 90 * dt, -88.f, 88.f);
    fov = std::clamp(fov - v.zoom * 60 * dt, 12.f, 110.f);
    const float h = rot.z * .017453293f, p = rot.x * .017453293f;
    const float speed = 5 * dt, x = std::cos(h), y = std::sin(h);
    pos.x += speed * (v.right * x - v.forward * y * std::cos(p));
    pos.y += speed * (v.right * y + v.forward * x * std::cos(p));
    pos.z += speed * (v.lift + v.forward * std::sin(p));
    // Keep the camera inside the loaded area.
    float dx = pos.x - origin.x, dy = pos.y - origin.y, dz = pos.z - origin.z;
    float distance = std::sqrt(dx * dx + dy * dy + dz * dz);
    if (distance > 80)
        pos = {origin.x + dx * 80 / distance, origin.y + dy * 80 / distance, origin.z + dz * 80 / distance};
    CAM::SET_CAM_COORD(handle, pos, FALSE);
    CAM::SET_CAM_ROT(handle, rot, 2, FALSE);
    CAM::SET_CAM_FOV(handle, fov);
}
} // namespace lens
