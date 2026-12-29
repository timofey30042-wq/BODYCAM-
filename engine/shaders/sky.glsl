// Процедурное небо: градиент, солнце, облака, звёзды. Используется в light.comp и при выпечке куба.
vec3 skyColor(vec3 dir, vec3 sunDir, vec3 sunColor, float night) {
    float up = clamp(dir.y * 0.5 + 0.5, 0.0, 1.0);
    vec3 zenith = mix(vec3(0.25, 0.38, 0.62), vec3(0.015, 0.02, 0.05), night);
    vec3 horizon = mix(vec3(0.75, 0.82, 0.95), vec3(0.08, 0.09, 0.14), night);
    vec3 ground = mix(vec3(0.35, 0.33, 0.3), vec3(0.03, 0.03, 0.04), night);
    vec3 c = dir.y > 0.0 ? mix(horizon, zenith, pow(dir.y, 0.55)) : mix(horizon, ground, clamp(-dir.y * 3.0, 0.0, 1.0));
    // солнце и ореол
    float sd = max(dot(dir, sunDir), 0.0);
    c += sunColor * pow(sd, 1400.0) * 30.0;
    c += sunColor * pow(sd, 12.0) * 0.12;
    c += sunColor * pow(sd, 3.0) * 0.06;
    // облака: fbm по проекции
    if (dir.y > 0.02) {
        vec2 cuv = dir.xz / max(dir.y, 0.02) * 1.4;
        float n = 0.0; float a = 0.5;
        vec2 q = cuv * 0.7 + vec2(uFrame.cam.cameraPos.w * 0.004, 0.0);
        for (int i = 0; i < 4; i++) {
            n += a * sin(q.x * 1.7 + cos(q.y * 1.3)) * cos(q.y * 1.9 - sin(q.x * 0.8)) * 0.5 + 0.5 * a;
            q = q * 2.1 + vec2(1.7, 9.2); a *= 0.5;
        }
        n = smoothstep(0.45, 0.9, n * 0.62);
        float fade = smoothstep(0.02, 0.25, dir.y);
        vec3 cloudCol = mix(vec3(0.9, 0.92, 0.98), vec3(0.12, 0.13, 0.17), night);
        c = mix(c, cloudCol * (0.7 + 0.5 * max(dot(sunDir, vec3(0, 1, 0)), 0.0)), n * fade * 0.75);
    }
    // звёзды
    if (night > 0.5 && dir.y > 0.0) {
        vec3 sd3 = dir * 220.0;
        vec3 cell = floor(sd3);
        float star = pow(max(0.0, sin(cell.x * 12.9898 + cell.y * 78.233 + cell.z * 37.719) * 43758.5453 - 0.997), 6.0) * 8.0;
        c += vec3(0.9, 0.95, 1.0) * star * smoothstep(0.0, 0.2, dir.y);
    }
    return c;
}
