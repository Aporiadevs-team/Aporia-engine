#version 450

// Procedural infinite sky (Z-up world). The view ray is rebuilt from the camera
// basis, so the sky is a pure function of the view direction. Colours are a
// vertical (altitude-based) three-zone gradient: burning horizon band -> mid
// sky -> zenith. Twilight adds a warm horizon band and a sun glow, night adds a
// moon and stars.
layout(set = 0, binding = 0) uniform SkyUniforms {
    vec4 cameraRight;
    vec4 cameraUp;
    vec4 cameraForward;
    vec4 cameraPosition;
    vec4 sunDirection;  // xyz toward the sun, w intensity (0 night .. 1 noon)
    vec4 sunColor;      // rgb colour, a unused
    vec4 skyParams;     // x horizon exponent, y haze, z glow, w tan(halfFovY)
    vec4 renderParams;  // x aspect
    vec4 twilight;      // rgb warm glow (dawn yellow / dusk pink), a intensity
    vec4 seasonSky;     // rgb zenith tint, a tint strength (0 = default palette)
    vec4 seasonHaze;    // rgb horizon tint
    vec4 fog;           // rgb weather fog colour, a horizon fog blend (0 = off)
} sky;

layout(location = 0) in vec2 fragUv;
layout(location = 0) out vec4 outColor;

float hash31(vec3 p) {
    p = fract(p * 0.3183099 + vec3(0.11, 0.17, 0.13));
    p *= 17.0;
    return fract(p.x * p.y * p.z * (p.x + p.y + p.z));
}

void main() {
    vec2 ndc = vec2(fragUv.x * 2.0 - 1.0, 1.0 - fragUv.y * 2.0);
    const float tanHalf = sky.skyParams.w;
    vec3 worldDir = normalize(
        sky.cameraForward.xyz +
        sky.cameraRight.xyz * (ndc.x * tanHalf * sky.renderParams.x) +
        sky.cameraUp.xyz * (ndc.y * tanHalf));

    const float elevationZ = clamp(worldDir.z, -1.0, 1.0);
    const float elevDeg = degrees(asin(elevationZ));
    const float daylight = clamp(sky.sunDirection.w, 0.0, 1.0);
    const float night = 1.0 - daylight;

    // Vertical three-zone gradient (day vs night blends by daylight). Season
    // tints scale the day palette; a zero strength leaves it untouched.
    vec3 zenithDay = vec3(0.160, 0.420, 0.950), zenithNight = vec3(0.006, 0.010, 0.025);
    vec3 midDay = vec3(0.320, 0.580, 0.950), midNight = vec3(0.010, 0.016, 0.040);
    // Horizon poles: the plain "no season" baseline. A season only nudges
    // the day horizon toward the season's horizon tint (seasonHaze), below.
    const vec3 horizonDay = vec3(0.72, 0.83, 0.96);
    const vec3 horizonNight = vec3(0.02, 0.026, 0.048);
    const float seasonStrength = clamp(sky.seasonSky.a, 0.0, 1.0);
    const vec3 zenithTint = mix(vec3(1.0), sky.seasonSky.rgb, seasonStrength);
    const vec3 horizonTint = mix(vec3(1.0), sky.seasonHaze.rgb, seasonStrength);
    const vec3 midTint = mix(zenithTint, horizonTint, 0.55);
    zenithDay *= zenithTint;
    midDay *= midTint;
    // Seasonal horizon tint should move the horizon beyond a gentle nudge: a
    // noticeable shift from the default cold horizon when a season is active.
    // The mix weight is scaled by seasonStrength, so a disabled season leaves
    // the plain horizon day pole untouched; 0.55 is the noticeable force.
    const float horizonShift = 0.55;
    vec3 dayHorizon = mix(horizonDay, horizonTint, mix(0.0, horizonShift, seasonStrength));
    vec3 zenith = mix(zenithNight, zenithDay, daylight);
    vec3 mid = mix(midNight, midDay, daylight);
    // The night/day blend uses the season-aware day horizon, not the hard
    // cold one, so the horizon stays warm/earthy during an active season.
    vec3 horizon = mix(horizonNight, dayHorizon, daylight);

    // Elevation in degrees: drives the three-zone gradient and the twilight
    // band. Clamped so the zone math never leaves [-90, 90].
    const float a = clamp(elevDeg, -90.0, 90.0);

    // Smooth, single-transition zones instead of hard steps at 30 deg / 90 deg.
    // lower = horizon -> mid over the bottom third, then -> zenith overhead.
    const float tLow = clamp(a / 30.0f, 0.0f, 1.0f);
    const float tHigh = clamp((a - 30.0f) / 60.0f, 0.0f, 1.0f);
    vec3 lower = mix(horizon, mid, tLow);
    vec3 upper = mix(zenith, mix(lower, zenith, tHigh), tHigh);

    // Smooth blend across the horizon: no hard if/else cut. Below the horizon
    // the sky fades toward the night horizon over ~20 deg; above it the day
    // gradient holds. This removes the jump at the horizon line.
    const float tDown = clamp((-a) / 20.0f, 0.0f, 1.0f);
    vec3 color = mix(upper, horizonNight * 0.6, tDown);

    // Scattered twilight light: when the sun is low (dawn/dusk) the warm glow
    // is strongest at the horizon and decays exponentially upward, blending
    // into the blue daytime sky above. It never covers the whole sky and has
    // no hard edge -- the exponential falloff fades to ~0 by ~50 deg, so the
    // warm colour merges into the gradient instead of standing as a strip.
    // lowSun=1 at the horizon, smoothly 0 once the sun climbs past ~17 deg.
    float sunHeight = clamp(sky.sunDirection.z, 0.0, 1.0);
    float lowSun = smoothstep(0.30, 0.0, sunHeight);
    float scatterFade = exp(-max(a, 0.0) / 18.0);      // 1 at horizon, ~0 by 50deg
    vec3 warmSky = sky.twilight.rgb * 1.25;
    color = mix(color, warmSky, clamp(lowSun * scatterFade * sky.twilight.a, 0.0, 0.7));

    vec3 sunDir = normalize(sky.sunDirection.xyz);
    float cosAngle = dot(worldDir, sunDir);

    // Sun disk + a tight glow (no wide halo). The glow is scaled down so a high
    // sun intensity does not inflate the disk across half the sky, and it fades
    // as the sun drops toward the horizon so a low sun stays a disk, not a bloom.
    float disk = smoothstep(0.9995, 0.9998, cosAngle);
    float glow = pow(max(cosAngle, 0.0), 400.0) * 0.5 * sunHeight
               + pow(max(cosAngle, 0.0), 96.0) * 0.03 * sunHeight;
    color += sky.sunColor.rgb * (disk + glow) * sky.sunDirection.w * sky.skyParams.z;

    // Sun corona: a bright core, a soft glare halo and four thin rays (a lens
    // star), like the reference's lamp coronas. Offset in camera right/up space.
    {
        const float lx = dot(worldDir, sky.cameraRight.xyz);
        const float ly = dot(worldDir, sky.cameraUp.xyz);
        const float sx = dot(sunDir, sky.cameraRight.xyz);
        const float sy = dot(sunDir, sky.cameraUp.xyz);
        const float r = length(vec2(lx - sx, ly - sy));
        // Round glow only -- no cross/star on the sun. The beams that reach the
        // camera come from the screen-space god rays in the tonemap pass.
        const float core = exp(-r * r / 0.00035) * 1.6 * clamp(sky.sunDirection.z, 0.0, 1.0)
                         + exp(-r * 10.0) * 0.12;
        const vec3 coronaColor = mix(sky.sunColor.rgb, vec3(1.0, 0.9, 0.7), 0.5);
        color += coronaColor * core * sky.sunDirection.w * 0.6;
    }

    // Night: moon opposite the sun, plus faint stars. The moon disk/glow use
    // a pow(180) and smoothstep that are ~0 away from the moon and multiplied
    // by night (0 in daytime) -- compute only when night actually contributes
    // so daytime pixels skip the per-fragment work entirely.
    if (night > 0.05) {
        vec3 moonDir = normalize(-sunDir);
        float moonCos = dot(worldDir, moonDir);
        float moonDisk = smoothstep(0.9993, 0.9998, moonCos);
        float moonGlow = pow(max(moonCos, 0.0), 180.0) * 0.25;
        color += vec3(0.86, 0.89, 0.96) * (moonDisk + moonGlow) * night;
        if (elevationZ > 0.0) {
            float stars = hash31(floor(worldDir * 320.0));
            stars = smoothstep(0.9975, 1.0, stars);
            color += vec3(stars) * night;
        }
    }

    // Weather fog collects toward the horizon so the sky matches the fogged
    // world without flattening the zenith.
    if (sky.fog.a > 0.0) {
        const float horizonWeight = 0.35 + 0.65 * (1.0 - clamp(elevationZ, 0.0, 1.0));
        color = mix(color, sky.fog.rgb, clamp(sky.fog.a * horizonWeight, 0.0, 0.9));
    }

    outColor = vec4(color, 1.0); // linear HDR; the tonemap pass converts to display
}
