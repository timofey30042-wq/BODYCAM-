// Игровая логика: игрок, оружие, ИИ, двери, HUD bodycam, меню.
#include "game.h"

namespace bv {

static inline float keyPitch(float v) { return v; }

// ---------------------------------------------------------------- меню
static const char* QUALITY_NAMES[4] = { "СЛАБЫЙ ПК", "СРЕДНЕЕ", "ВЫСОКОЕ", "УЛЬТРА" };

void Game::cycleQuality() {
    settings.quality = (settings.quality + 1) % 4;
    settings.autoQuality = 0;               // ручной выбор отключает автодетект
    g_r.quality().applyProfile(settings.quality);
    g_r.quality().renderScale = std::min(g_r.quality().renderScale, g_r.quality().renderScaleCap);
    settings.save(appDir() + "/settings.ini");
    LOGI("Профиль графики: %s", QUALITY_NAMES[settings.quality]);
}

void Game::processMenuInput(InputState& in) {
    static const int items = 6;
    if (in.keyPressed['W'] || in.mousePressed[0]) menuSel += in.mousePressed[0] ? 0 : -1;
    if (in.keyPressed['S']) menuSel += 1;
    menuSel = (menuSel + items) % items;
    if (in.keyPressed[KEY_RETURN()] || (in.uiMouseClick && hoverBtn >= 0)) {
        int sel = in.uiMouseClick ? hoverBtn : menuSel;
        switch (sel) {
            case 0: levelSel = 0; loadLevel(levelSel); break;
            case 1: levelSel = 1; loadLevel(levelSel); break;
            case 2: levelSel = 2; loadLevel(levelSel); break;
            case 3: cycleQuality(); break;
            case 4: settings.sensitivity += 0.25f; if (settings.sensitivity > 3) settings.sensitivity = 0.5f; settings.save(appDir() + "/settings.ini"); break;
            case 5: quit_ = true; break;
        }
    }
    if (in.keyPressed['R']) cycleQuality();
}

void Game::renderMenu(InputState& in) {
    float W = (float)settings.width, H = (float)settings.height;
    g_r.uiRect(0, 0, W, H, Vec4(0.02f, 0.02f, 0.03f, 0.55f));
    g_r.uiText(W * 0.08f, H * 0.10f, "BODYCAM ULTRA", H * 0.09f, Vec4(0.95f, 0.96f, 0.98f, 1));
    g_r.uiText(W * 0.082f, H * 0.10f + H * 0.095f, "Собственный движок. Запись с нагрудной камеры.", H * 0.025f, Vec4(0.6f, 0.62f, 0.68f, 1));
    const char* items[6] = {};
    static char buf[6][128];
    snprintf(buf[0], 128, "Операция: Заброшенное здание");
    snprintf(buf[1], 128, "Операция: Ночной двор");
    snprintf(buf[2], 128, "Полигон: Огневой рубеж");
    snprintf(buf[3], 128, "Графика: %s%s", QUALITY_NAMES[settings.quality & 3], settings.autoQuality ? " (авто)" : "");
    snprintf(buf[4], 128, "Чувствительность: %.2f", settings.sensitivity);
    snprintf(buf[5], 128, "Выход");
    for (int i = 0; i < 6; i++) items[i] = buf[i];
    hoverBtn = -1;
    for (int i = 0; i < 6; i++) {
        float y = H * 0.34f + i * H * 0.075f;
        bool hover = uiHit(W * 0.08f, y - H * 0.02f, W * 0.5f, H * 0.06f);
        if (hover) hoverBtn = i;
        bool sel = (i == menuSel) || hover;
        if (sel) g_r.uiRect(W * 0.078f, y - H * 0.024f, W * 0.42f, H * 0.062f, Vec4(0.9f, 0.3f, 0.15f, 0.25f));
        g_r.uiText(W * 0.085f, y, items[i], H * 0.035f, sel ? Vec4(1, 0.95f, 0.9f, 1) : Vec4(0.55f, 0.56f, 0.6f, 1));
    }
    g_r.uiText(W * 0.08f, H * 0.92f, "W/S — выбор, Enter — подтвердить, R — качество графики (изменение теней — после перезапуска)", H * 0.024f, Vec4(0.45f, 0.46f, 0.5f, 1));
}

// ---------------------------------------------------------------- игрок
void Game::updatePlayer(InputState& in, float dt) {
    if (state == GameState::DEAD) {
        // камера падает
        pitch = lerpf(pitch, rad(-35), dt * 2);
        camRoll.step(0.6f, 30, 8, dt);
        return;
    }
    float sens = 0.0022f * settings.sensitivity;
    yaw -= in.mouseDx * sens;
    pitch = clampf(pitch - in.mouseDy * sens, rad(-85), rad(85));
    crouch = in.keys[KEY_CTRL()] || in.keys['C'];
    sprinting = in.keys[KEY_SHIFT()] && !crouch && stamina > 5;
    Vec3 fwd(-sinf(yaw), 0, -cosf(yaw));
    Vec3 right(cosf(yaw), 0, -sinf(yaw));
    Vec3 wish;
    if (in.keys['W']) wish += fwd;
    if (in.keys['S']) wish -= fwd;
    if (in.keys['D']) wish += right;
    if (in.keys['A']) wish -= right;
    if (lengthSq(wish) > 0) wish = normalize(wish);
    float speed = crouch ? 1.9f : sprinting ? 5.6f : 3.4f;
    if (adsBlend > 0.5f) speed *= 0.6f;
    if (sprinting) stamina = std::max(0.f, stamina - dt * 12);
    else stamina = std::min(100.f, stamina + dt * 9);
    Vec3 targetVel = wish * speed;
    float accel = grounded ? 12 : 3;
    playerVel.x = lerpf(playerVel.x, targetVel.x, clampf(accel * dt, 0, 1));
    playerVel.z = lerpf(playerVel.z, targetVel.z, clampf(accel * dt, 0, 1));
    if (in.keys[KEY_SPACE()] && grounded) { playerVel.y = 4.6f; grounded = false; }
    playerVel.y -= 12 * dt;
    auto res = g_physics.moveCharacter(playerPos, playerVel, dt, 0.3f, crouch ? 1.3f : 1.75f);
    playerPos = res.pos;
    grounded = res.grounded;
    if (res.grounded && playerVel.y < 0) playerVel.y = 0;
    // покачивание (bodycam)
    float speed2 = sqrtf(playerVel.x * playerVel.x + playerVel.z * playerVel.z);
    bobAmp = lerpf(bobAmp, clampf(speed2 / 5.6f, 0, 1), dt * 6);
    if (grounded && speed2 > 0.5f) bobPhase += dt * (crouch ? 5.2f : sprinting ? 11.5f : 8.2f);
    swayX.step(sinf(bobPhase) * 1.0f * bobAmp, 60, 12, dt);
    swayY.step(fabsf(cosf(bobPhase)) * 0.8f * bobAmp, 60, 12, dt);
    camRoll.step(-in.keys['D'] * 1.0f + in.keys['A'] * 1.0f, 40, 9, dt);
    // шаги
    static float stepAcc = 0;
    stepAcc += speed2 * dt;
    float stepLen = sprinting ? 1.9f : crouch ? 1.1f : 1.5f;
    if (grounded && stepAcc > stepLen) { stepAcc = 0; playFootstep(); }
    // аптечки
    for (Pickup& p : pickups) {
        if (p.taken) continue;
        Vec3 d = p.pos - playerPos; d.y = 0;
        if (lengthSq(d) < 1.2f) {
            p.taken = true;
            if (p.kind == 0) { health = std::min(100.f, health + 50); setMsg("Аптечка использована"); g_audio.play("draw", 0.6f); }
            else { weapons[curWeapon].reserve += 60; setMsg("Патроны пополнены"); g_audio.play("ammo", 0.7f); }
        }
    }
    // взаимодействие с дверями
    if (in.keyPressed['E']) {
        Vec3 eye = eyePos();
        Vec3 fwd3(-sinf(yaw), 0, -cosf(yaw));
        RayHit h = g_physics.raycast(eye, fwd3, 2.2f);
        if (h.t >= 0 && h.collider != UINT32_MAX && g_physics.colliders[h.collider].doorId != 0xFF) {
            DoorDef& d = level_.doors[g_physics.colliders[h.collider].doorId];
            d.target = d.target > 45 ? 0 : 105;
            g_audio.play("metal", 0.5f, 0.08f, 0.3f);
        }
    }
    // граната
    if (in.keyPressed['G'] && grenades > 0 && nadeCd <= 0) throwGrenade();
    nadeCd -= dt;
    // смерть за границей мира
    if (playerPos.y < -5) damagePlayer(1000, playerPos);
}

void Game::playFootstep() {
    uint8_t surf = level_.surfaceAt(playerPos);
    g_audio.footstep(surf, sprinting ? 1.2f : crouch ? 0.5f : 0.85f);
}

// ---------------------------------------------------------------- оружие
void Game::updateWeapon(InputState& in, float dt) {
    if (curWeapon < 0 || curWeapon > 2 || weapons[curWeapon].def < 0 || weapons[curWeapon].def >= N_WEAPONS) return;
    fireCd -= dt;
    adsBlend = lerpf(adsBlend, in.mouse[1] && reloadT <= 0 ? 1.f : 0.f, dt * 12);
    kickBack = std::max(0.f, kickBack - dt * 4);
    if (reloadT > 0) {
        reloadT -= dt;
        reloadAnim = 1 - reloadT / WPN_DEFS[weapons[curWeapon].def].reload;
        if (reloadT <= 0) {
            Weapon& w = weapons[curWeapon];
            int need = WPN_DEFS[w.def].mag - w.ammo;
            int take = std::min(need, w.reserve);
            w.ammo += take; w.reserve -= take;
            reloadAnim = -1;
        }
        return;
    }
    if (in.keyPressed['R']) {
        Weapon& w = weapons[curWeapon];
        if (w.ammo < WPN_DEFS[w.def].mag && w.reserve > 0) {
            reloadT = WPN_DEFS[w.def].reload;
            g_audio.play("rifle-out", 0.5f, 0.1f, 0.1f);
        }
    }
    // смена оружия
    static int lastWheel = 0;
    if (in.keyPressed['1']) curWeapon = 0;
    if (in.keyPressed['2']) curWeapon = 1;
    if (in.keyPressed['3']) curWeapon = 2;
    if (in.wheel != 0) curWeapon = (curWeapon + (in.wheel > 0 ? 1 : -1) + 3) % 3;
    bool wantFire = WPN_DEFS[weapons[curWeapon].def].auto_ ? in.mouse[0] : in.mousePressed[0];
    if (wantFire && fireCd <= 0) fireWeapon();
}

void Game::fireWeapon() {
    Weapon& w = weapons[curWeapon];
    const WeaponDef& d = WPN_DEFS[w.def];
    if (w.ammo <= 0) { g_audio.play("empty", 0.5f); fireCd = 0.3f; return; }
    w.ammo--;
    fireCd = d.interval;
    Vec3 origin = eyePos();
    Vec3 fwd(-sinf(yaw) * cosf(pitch), sinf(pitch), -cosf(yaw) * cosf(pitch));
    // разброс: при прицеливании меньше
    float spread = d.spread * (1 - adsBlend * 0.7f) * (sprinting ? 2.5f : 1);
    recoilSpring.step(recoilSpring.x + d.kick * 0.25f, 300, 22, 0.016f);
    kickBack = 1;
    gunSwayZ.v += d.kick * 1.4f;
    pitch += d.kick * 0.007f;
    g_audio.play(d.sound, 0.85f, 0.06f, 0.4f);
    g_audio.play("casing", 0.12f, 0.2f, 0);
    // muzzle вспышка
    Vec3 muzzle = origin + fwd * (0.35f + d.barrel);
    g_r.addLight(muzzle, Vec3(1, 0.7f, 0.35f), 7, 8);
    g_r.emitParticles({ muzzle, 0.1f, -fwd * 2.0f, 0.12f, 0.5f, 3, 1.0f, (uint32_t)(time_ * 1000.0f) });
    g_r.emitParticles({ muzzle, 0.05f, Vec3(0, 0.6f, 0), 0.25f, 1.2f, 6, 1.0f, (uint32_t)(time_ * 1000 + 3) });
    // гильза
    if (d.auto_ || true) {
        PhysBody casing;
        casing.pos = origin + fwd * 0.4f;
        casing.vel = fwd * 1.2f + Vec3((rng.f() - 0.5f) * 2, 2.2f, (rng.f() - 0.5f) * 2);
        casing.half = Vec3(0.012f, 0.024f, 0.012f);
        casing.mass = 0.01f; casing.restitution = 0.4f; casing.kind = 3; casing.surface = SURF_METAL;
        casing.mesh = -1; casing.material = -1;
        g_physics.addBody(casing);
        if (g_physics.bodies.size() > 40) g_physics.bodies[g_physics.bodies.size() - 41].active = false;
    }
    // попадания
    for (int pel = 0; pel < d.pellets; pel++) {
        Vec3 dir = normalize(fwd + Vec3((rng.f() - .5f) * spread * 2, (rng.f() - .5f) * spread * 2, (rng.f() - .5f) * spread * 2));
        RayHit h = g_physics.raycast(origin, dir, 100, true);
        float bestT = h.t >= 0 ? h.t : 100;
        // враги (капсулы)
        Enemy* hitEnemy = nullptr;
        float eT = bestT;
        for (Enemy& e : enemies) {
            if (!e.alive) continue;
            float headR = 0.16f, bodyR = 0.32f;
            Vec3 head = e.pos + Vec3(0, e.zombie ? 1.55f : 1.62f, 0);
            float t;
            if (raySphere(origin, dir, head, headR, eT, &t)) { eT = t; hitEnemy = &e; }
            if (raySphere(origin, dir, e.pos + Vec3(0, 1.1f, 0), bodyR, eT, &t) && t < eT) { eT = t; hitEnemy = &e; }
        }
        if (hitEnemy) {
            float dmg = d.damage * (eT < 2.5f ? 1.3f : 1);
            hitEnemy->hp -= dmg;
            hitEnemy->pain = 0.3f;
            hitEnemy->alerted = true;
            g_audio.playAt("flesh", hitEnemy->pos, 0.6f);
            g_r.emitParticles({ origin + dir * eT, 0.1f, dir * 1.0f + Vec3(0, 0.5f, 0), 0.08f, 0.4f, 8, 4.0f, (uint32_t)(time_ * 1000.0f + 7) });
            if (hitEnemy->hp <= 0) killEnemy(*hitEnemy);
            else hitEnemy->skel.play(hitEnemy->zombie ? "Zombie_Idle_Loop" : "Hit_Chest", 1, 0.15f, false, 1);
        } else if (h.t >= 0) {
            // эффект удара по поверхности
            const char* snds[SURF_GLASS + 1] = { "brick", "wood", "ricochet", "splash", "metal", "brick", "glass" };
            g_audio.playAt(snds[h.surface], h.pos, 0.5f);
            g_r.emitParticles({ h.pos + h.normal * 0.03f, 0.05f, h.normal * 1.5f, 0.05f, 0.3f, 8, 2.0f, (uint32_t)(time_ * 1000.0f + 11) });
            g_r.emitParticles({ h.pos + h.normal * 0.05f, 0.15f, h.normal * 0.8f, 0.12f, 0.8f, 4, 0.0f, (uint32_t)(time_ * 1000.0f + 13) });
            // следы от пуль на телах пропсов (толчок)
            for (PhysBody& b : g_physics.bodies) {
                if (!b.active) continue;
                AABB bb(b.pos - b.half, b.pos + b.half);
                if (rayAABB(origin, dir, bb, bestT) >= 0) {
                    b.vel += dir * 1.2f * d.damage * 0.02f;
                    b.sleeping = false;
                }
            }
        }
    }
    tracers_.push_back({ muzzle, muzzle + fwd * 30, 0.05f });
}

void Game::throwGrenade() {
    grenades--;
    nadeCd = 1;
    g_audio.play("pin", 0.5f);
    Vec3 fwd(-sinf(yaw) * cosf(pitch), sinf(pitch) + 0.25f, -cosf(yaw) * cosf(pitch));
    PhysBody g;
    g.pos = eyePos() + fwd * 0.5f;
    g.vel = fwd * 9.5f;
    g.half = Vec3(0.07f, 0.07f, 0.07f);
    g.mass = 0.4f; g.restitution = 0.45f; g.kind = 2; g.timer = 2.2f;
    g.mesh = -1; g.material = -1;
    g_physics.addBody(g);
}

void Game::damagePlayer(float dmg, Vec3 from) {
    if (state == GameState::DEAD) return;
    health -= dmg;
    damageFlash = 1;
    g_audio.play("hurt", 0.7f);
    recoilSpring.v -= 4;
    if (health <= 0) {
        state = GameState::DEAD;
        g_audio.play("death", 0.8f);
        setMsg("СИГНАЛ ПОТЕРЯН", 10);
    }
    (void)from;
}

// ---------------------------------------------------------------- враги
void Game::updateEnemies(float dt) {
    Vec3 eye = eyePos();
    for (Enemy& e : enemies) {
        if (!e.alive) {
            if (e.ragdollDelay >= 0) {
                e.ragdollDelay -= dt;
                e.skel.ragdollStep(dt, &g_physics);
                if (e.ragdollDelay < 0) e.skel.ragdollActive = false;
            }
            continue;
        }
        Vec3 toPlayer = playerPos - e.pos;
        float distP = length(toPlayer);
        // смерть -> рэгдолл
        if (e.hp <= 0) { killEnemy(e); continue; }
        e.pain = std::max(0.f, e.pain - dt);
        // видимость
        bool sees = false;
        if (distP < 28) {
            Vec3 dir = normalize(toPlayer);
            RayHit h = g_physics.raycast(e.pos + Vec3(0, 1.5f, 0), dir, distP);
            sees = h.t < 0 || h.t > distP - 0.6f;
            float dotF = dot(Vec3(cosf(e.yaw), 0, sinf(e.yaw)), dir);
            sees = sees && (dotF > 0.1f || e.alerted);
        }
        if (sees) { e.seeTimer += dt; if (e.seeTimer > 0.25f) e.alerted = true; }
        else e.seeTimer = std::max(0.f, e.seeTimer - dt);
        // движение
        Vec3 wish;
        if (e.zombie) {
            if (e.alerted && distP > 1.2f) wish = normalize(toPlayer);
            else if (!e.alerted) {
                e.think -= dt;
                if (e.think <= 0) { e.think = 2 + rng.f() * 3; e.target = level_.patrolPoints[rng.range(0, (int)level_.patrolPoints.size() - 1)]; }
                if (lengthSq(e.target - e.pos) > 4) wish = normalize(e.target - e.pos);
            }
            if (distP < 1.4f && e.shootCd <= 0) {
                e.shootCd = 1.2f;
                damagePlayer(12, e.pos);
                g_audio.playAt("zattack", e.pos, 0.8f);
                e.skel.play("Zombie_Scratch", 1, 0.2f, false, 1);
            }
            e.shootCd -= dt;
        } else {
            if (e.alerted) {
                if (distP > 14) wish = normalize(toPlayer);
                else if (distP < 7) wish = -normalize(toPlayer);
                else {  // страйф
                    Vec3 side = Vec3(-toPlayer.z, 0, toPlayer.x);
                    wish = normalize(side) * ((int)(time_ * 0.7f + (size_t)(&e - enemies.data())) % 2 ? 1 : -1);
                }
                // стрельба очередями
                e.shootCd -= dt;
                if (sees && e.shootCd <= 0) {
                    if (e.burst > 0) {
                        e.burst--;
                        e.shootCd = 0.12f;
                        // выстрел по игроку с разбросом
                        Vec3 from = e.pos + Vec3(0, 1.45f, 0);
                        Vec3 dir = normalize(eye - from + Vec3((rng.f() - .5f) * 0.16f, (rng.f() - .5f) * 0.16f, (rng.f() - .5f) * 0.16f));
                        RayHit h = g_physics.raycast(from, dir, distP + 2);
                        float tWall = h.t >= 0 ? h.t : 100;
                        float t;
                        Vec3 bodyC = eye - Vec3(0, 0.4f, 0);
                        if (raySphere(from, dir, bodyC, 0.42f, tWall, &t) || raySphere(from, dir, eye, 0.2f, tWall, &t)) {
                            damagePlayer(9 + rng.f() * 6, e.pos);
                            g_audio.play("ricochet", 0.4f);
                        }
                        g_audio.playAt(e.gunModel ? "ar" : "ar", e.pos, 0.5f, -1, 0.5f);
                        g_r.addLight(from + dir * 0.5f, Vec3(1, 0.7f, 0.35f), 6, 5);
                        e.skel.play(e.gunModel ? "Idle_Loop" : "Idle_Loop", 1, 0.1f, false, 1);
                    } else {
                        e.burst = 3 + (int)(rng.f() * 3);
                        e.shootCd = 0.7f + rng.f() * 0.8f;
                    }
                }
            } else {
                e.think -= dt;
                if (e.think <= 0) { e.think = 3 + rng.f() * 4; e.patrolIdx = (e.patrolIdx + 1) % (int)level_.patrolPoints.size(); e.target = level_.patrolPoints[e.patrolIdx]; }
                if (lengthSq(e.target - e.pos) > 4) wish = normalize(e.target - e.pos);
                if (rng.f() < 0.005f) g_audio.playAt("zroam", e.pos, 0.3f);
            }
        }
        float speed = e.zombie ? (e.alerted ? 2.6f : 0.7f) : (e.alerted ? 3.2f : 1.2f);
        Vec3 tv = wish * speed;
        e.vel.x = lerpf(e.vel.x, tv.x, clampf(dt * 8, 0, 1));
        e.vel.z = lerpf(e.vel.z, tv.z, clampf(dt * 8, 0, 1));
        e.vel.y -= 12 * dt;
        auto res = g_physics.moveCharacter(e.pos, e.vel, dt, 0.3f, 1.75f);
        e.pos = res.pos;
        if (res.grounded && e.vel.y < 0) e.vel.y = 0;
        // поворот к цели
        if (lengthSq(wish) > 0 || e.alerted) {
            float want = atan2f(-normalize(e.alerted && !e.zombie ? toPlayer : wish).x, -normalize(e.alerted && !e.zombie ? toPlayer : wish).z);
            e.yaw = lerpf(e.yaw, want, clampf(dt * 6, 0, 1));
        }
        // анимация по скорости
        float sp = sqrtf(e.vel.x * e.vel.x + e.vel.z * e.vel.z);
        const char* clip = e.zombie ? (sp > 0.4f ? "Zombie_Walk_Fwd_Loop" : "Zombie_Idle_Loop")
            : sp > 2.4f ? "Jog_Fwd_Loop" : sp > 0.4f ? "Walk_Loop" : "Idle_Loop";
        e.skel.play(clip, 0, 0.22f, true, clampf(sp / (e.zombie ? 1.6f : 2.6f), 0.6f, 1.6f));
        e.skel.update(dt, e.vel);
        // голова к игроку
        if (e.alerted) {
            int head = e.skel.boneIndex("Head");
            if (head >= 0) e.skel.rotateBone(head, Vec3(1, 0, 0), clampf((1.5f - distP * 0.02f) * 0.2f, -0.4f, 0.4f));
        }
        if (e.zombie && rng.f() < 0.004f) g_audio.playAt(e.alerted ? "zalert" : "zroam", e.pos, 0.5f);
    }
    // волны зомби на ночном дворе
    if (level_.kind_ == 1) {
        bool allDead = true;
        for (Enemy& e : enemies) if (e.alive) allDead = false;
        if (allDead && wave < 5) spawnWave();
        if (allDead && wave >= 5) state = GameState::WIN;
    }
}

void Game::spawnWave() {
    wave++;
    setMsg("Волна " + std::to_string(wave) + " из 5", 3);
    g_audio.play("zalert", 0.7f);
    for (int i = 0; i < 4 + wave * 2; i++) {
        Vec3 p = level_.enemySpawns[i % level_.enemySpawns.size()] + Vec3(rng.f() * 6 - 3, 0, rng.f() * 6 - 3);
        spawnEnemy(p, true);
    }
}

void Game::killEnemy(Enemy& e) {
    e.alive = false;
    kills++;
    g_audio.playAt(e.zombie ? "zdie" : "death", e.pos, 0.7f);
    e.skel.play("Death01", 0, 0.1f, false, 1.2f);
    e.skel.update(0.01f, Vec3());
    e.ragdollDelay = 2.5f;
    e.skel.ragdollInit(Vec3((rng.f() - .5f) * 2, 1, (rng.f() - .5f) * 2));
    g_r.emitParticles({ e.pos + Vec3(0, 1.2f, 0), 0.3f, Vec3(0, 1, 0), 0.1f, 0.8f, 10, 4.0f, (uint32_t)(time_ * 1000.0f + 17) });
}

// ---------------------------------------------------------------- двери
void Game::updateDoors(float dt) {
    for (DoorDef& d : level_.doors) {
        float diff = d.target - d.angle;
        if (fabsf(diff) > 0.5f) {
            d.angVel = lerpf(d.angVel, signf(diff) * 60, dt * 6);
            d.angle += d.angVel * dt;
            if ((d.angle - d.target) * signf(diff) > 0) { d.angle = d.target; d.angVel = 0; }
        } else d.angVel = 0;
        d.angle = clampf(d.angle, 0, 110);
        g_physics.updateDoorBox(d.colliderIdx, level_.doorBox(d));
        // скрип двери
        if (fabsf(d.angVel) > 10 && rng.f() < 0.02f) g_audio.playAt("wood", level_.doorBox(d).center(), 0.2f);
    }
}

// ---------------------------------------------------------------- вьюмодель
void Game::updateViewmodel(float dt) {
    if (curWeapon < 0 || weapons[curWeapon].def < 0) return;
    const WeaponDef& d = WPN_DEFS[weapons[curWeapon].def];
    recoilSpring.step(0, 300, 22, dt);
    // позиция оружия в пространстве камеры
    float hipX = 0.22f, hipY = -0.22f, hipZ = -0.45f;
    float adsX = 0.0f, adsY = -0.045f, adsZ = -0.28f;
    float rl = reloadAnim >= 0 ? sinf(reloadAnim * BV_PI) : 0;
    gunSwayX.step(swayX.x * 0.02f * (1 - adsBlend), 90, 14, dt);
    gunSwayY.step(swayY.x * 0.02f * (1 - adsBlend), 90, 14, dt);
    gunSwayZ.step(0, 120, 16, dt);
    Vec3 targetPos(
        lerpf(hipX, adsX, adsBlend) + gunSwayX.x - rl * 0.05f,
        lerpf(hipY, adsY, adsBlend) + gunSwayY.x - rl * 0.18f,
        lerpf(hipZ, adsZ, adsBlend) + gunSwayZ.x * 0.06f + kickBack * 0.05f);
    gunLocalPos = lerp(gunLocalPos, targetPos, clampf(dt * 14, 0, 1));
    gunLocalRotEuler = Vec3(
        lerpf(0.03f, 0, adsBlend) - rl * 0.5f - recoilSpring.x * 0.1f,
        lerpf(0.06f, 0, adsBlend) + rl * 0.4f,
        rl * 0.3f);
    // трансформ оружия в пространстве камеры
    Mat4 camM = cameraMatrix();
    Mat4 local = Mat4::translation(gunLocalPos)
        * Mat4::rotationX(gunLocalRotEuler.x) * Mat4::rotationY(gunLocalRotEuler.y) * Mat4::rotationZ(gunLocalRotEuler.z);
    // модель оружия: парта в мировых координатах
    Mat4 gunMat = camM * local;
    if (gunInstance < 0) gunInstance = g_r.addInstance(-1, -1, gunMat, 1);
    // парта оружия (магазин скрыт при перезарядке)
    bool magOut = reloadAnim > 0.15f && reloadAnim < 0.8f;
    for (auto& gp : gunParts_) {
        if (gp.mag && magOut) continue;
        g_r.addInstance(gp.mesh, gp.mat, gunMat, 1, 0);
    }
    // руки: IK к хвату
    Mat4 gripR = gunMat * Mat4::translation(d.grip);
    Mat4 gripL = gunMat * Mat4::translation(d.grip2);
    Vec3 shoulderR = camM.transformPoint(Vec3(0.18f, -0.32f, 0.12f));
    Vec3 shoulderL = camM.transformPoint(Vec3(-0.18f, -0.30f, 0.12f));
    Vec3 targetR = gripR.translation();
    Vec3 targetL = gripL.translation() + Vec3(0, 0.05f, 0.05f);
    armsSkel.bindPose();
    armsSkel.twoBoneIK(armsSkel.boneIndex("upperarm_r"), armsSkel.boneIndex("lowerarm_r"), targetR, shoulderR + Vec3(0, -1, 0.3f));
    armsSkel.twoBoneIK(armsSkel.boneIndex("upperarm_l"), armsSkel.boneIndex("lowerarm_l"), targetL, shoulderL + Vec3(0, -1, 0.3f));
    if (armsInstance < 0) {
        armsMeshId_ = g_r.addMeshFromAsset("arms_hi", true);
        if (g_r.materialByName("arms") < 0) {
            armsMaterial_ = g_r.createMaterialFromAsset("arms", Vec4(1, 1, 1, 0), Vec4(1, 1, 1, 1), Vec4(0.3f, 0, 8, 0));
        }
        armsInstance = g_r.addInstance(armsMeshId_, armsMaterial_, Mat4::identity(), 1, 0);
        }
    if (armsInstance >= 0) g_r.setSkinPalette(armsInstance, armsSkel.palette.data(), (int)armsSkel.palette.size());
    // руки в список скиннинга
    if (armsInstance >= 0 && armsMeshId_ >= 0) {
        skinListCache_.push_back({ (uint32_t)armsInstance, g_r.meshSkinSrc(armsMeshId_), g_r.meshVertexCount(armsMeshId_), armsSkinBase_ });
    }
}

void Game::emitFrameParticles() {
    // дождь: непрерывный эмиттер вокруг игрока
    if (level_.kind_ == 1 && g_r.quality().particles) {
        g_r.emitParticles({ playerPos + Vec3(0, 14, 0), 14.0f, Vec3(0, -13, 0), 0.05f, 1.4f, 24, 5.0f, (uint32_t)(time_ * 900.0f) });
    }
    // пыль в интерьере
    if (level_.kind_ == 0 && (int)(time_ * 8) % 2 == 0) {
        g_r.emitParticles({ eyePos() + Vec3(rng.f() * 8 - 4, 1.5f, rng.f() * 8 - 4), 1.0f, Vec3(0, 0.05f, 0), 0.02f, 4.0f, 4, 0.0f, (uint32_t)(time_ * 700.0f) });
    }
}

// ---------------------------------------------------------------- HUD
void Game::renderHUD() {
    float W = (float)settings.width, H = (float)settings.height;
    Vec4 osdCol(0.85f, 0.88f, 0.9f, 0.9f);
    // красный REC с миганием
    if ((int)(time_ * 1.5f) % 2 == 0) g_r.uiRect(W * 0.955f, H * 0.045f, 14, 14, Vec4(0.9f, 0.1f, 0.08f, 0.95f), 7);
    g_r.uiText(W * 0.945f, H * 0.085f, "REC", H * 0.026f, osdCol, "mono");
    // часы (как на камере)
    time_t t = (time_t)(1700000000.0 + time_ * 60);
    struct tm* lt = gmtime(&t);
    char buf[128];
    snprintf(buf, 128, "%02d:%02d:%02d", lt->tm_hour, lt->tm_min, lt->tm_sec);
    g_r.uiText(W * 0.04f, H * 0.05f, buf, H * 0.03f, osdCol, "mono");
    snprintf(buf, 128, "2024-11-%02d  CAM-02  UNIT 4", 12 + curLevel_);
    g_r.uiText(W * 0.04f, H * 0.085f, buf, H * 0.02f, Vec4(0.55f, 0.58f, 0.62f, 0.8f), "mono");
    // батарея
    float bat = 0.6f + 0.35f * sinf(time_ * 0.05f);
    g_r.uiRect(W * 0.04f, H * 0.12f, 60, 10, Vec4(0, 0, 0, 0.4f));
    g_r.uiRect(W * 0.04f, H * 0.12f, 60 * bat, 10, Vec4(0.5f, 0.9f, 0.4f, 0.9f));
    snprintf(buf, 128, "BAT %d%%", (int)(bat * 100));
    g_r.uiText(W * 0.04f + 70, H * 0.115f, buf, H * 0.02f, osdCol, "mono");
    // прицел (маленький, в стиле камеры — только если не ADS с оптикой)
    if (adsBlend < 0.6f) {
        float cx = W * .5f, cy = H * .5f;
        g_r.uiRect(cx - 1, cy - 7, 2, 5, Vec4(1, 1, 1, 0.75f));
        g_r.uiRect(cx - 1, cy + 3, 2, 5, Vec4(1, 1, 1, 0.75f));
        g_r.uiRect(cx - 7, cy - 1, 5, 2, Vec4(1, 1, 1, 0.75f));
        g_r.uiRect(cx + 3, cy - 1, 5, 2, Vec4(1, 1, 1, 0.75f));
    } else {
        const WeaponDef& d = WPN_DEFS[weapons[curWeapon].def];
        if (d.scope == 2) {
            // оптика: виньетка кругом
            g_r.uiRect(0, 0, W, H * 0.5f - H * 0.3f, Vec4(0, 0, 0, 0.97f));
        } else {
            // коллиматор: точка
            g_r.uiRect(W * .5f - 2, H * .5f - 2, 4, 4, Vec4(1, 0.25f, 0.15f, 0.95f), 2);
        }
    }
    // патроны (в правом нижнем, как OSD)
    Weapon& w = weapons[curWeapon];
    snprintf(buf, 128, "%s  %d/%d", WPN_DEFS[w.def].name, w.ammo, w.reserve);
    g_r.uiText(W * 0.80f, H * 0.90f, buf, H * 0.032f, osdCol, "mono");
    if (reloadT > 0) g_r.uiText(W * 0.80f, H * 0.86f, "PEREZARADKA...", H * 0.026f, Vec4(0.95f, 0.8f, 0.3f, 0.9f), "mono");
    // гранаты и здоровье (крупные цифры поверх камеры)
    snprintf(buf, 128, "HP %d  GRN %d", (int)std::max(health, 0.f), grenades);
    g_r.uiText(W * 0.04f, H * 0.90f, buf, H * 0.03f, health < 35 ? Vec4(1, 0.3f, 0.2f, 0.95f) : osdCol, "mono");
    // волна / задача
    if (!msg.empty() && msgTimer > 0) {
        g_r.uiText(W * 0.4f, H * 0.2f, msg.c_str(), H * 0.038f, Vec4(1, 1, 1, clampf(msgTimer, 0, 1)), "mono");
    }
    if (level_.kind_ == 1) {
        snprintf(buf, 128, "WAVE %d/5  KILLS %d", wave, kills);
        g_r.uiText(W * 0.04f, H * 0.16f, buf, H * 0.026f, osdCol, "mono");
    } else {
        int alive = 0;
        for (auto& e : enemies) if (e.alive) alive++;
        snprintf(buf, 128, "CILI %d  KILLS %d", alive, kills);
        g_r.uiText(W * 0.04f, H * 0.16f, buf, H * 0.026f, osdCol, "mono");
    }
    // урон: красная рамка
    if (damageFlash > 0) {
        Vec4 red(0.8f, 0.05f, 0.03f, damageFlash * 0.5f);
        g_r.uiRect(0, 0, W, H * 0.03f, red);
        g_r.uiRect(0, H * 0.97f, W, H * 0.03f, red);
        g_r.uiRect(0, 0, W * 0.03f, H, red);
        g_r.uiRect(W * 0.97f, 0, W * 0.03f, H, red);
    }
    // пауза
    if (state == GameState::PAUSED) {
        g_r.uiText(W * .5f - H * 0.05f, H * 0.45f, "PAUZA", H * 0.07f, Vec4(1, 1, 1, 1));
        g_r.uiText(W * .5f - H * 0.06f, H * 0.55f, "P — prodolzit, Q — v meniu", H * 0.03f, Vec4(0.8f, 0.8f, 0.85f, 1));
    }
    if (state == GameState::DEAD) {
        g_r.uiText(W * .5f - H * 0.09f, H * 0.42f, "SIGNAL POTERYAN", H * 0.06f, Vec4(1, 0.2f, 0.15f, 1), "mono");
        g_r.uiText(W * .5f - H * 0.05f, H * 0.52f, "R — perezapusk", H * 0.03f, Vec4(0.8f, 0.8f, 0.85f, 1));
        if (input.keyPressed['R']) loadLevel(curLevel_);
    }
    if (state == GameState::WIN) {
        g_r.uiText(W * .5f - H * 0.07f, H * 0.42f, "RAION OCHISHEN", H * 0.05f, Vec4(0.4f, 1, 0.5f, 1), "mono");
        if (input.keyPressed[KEY_RETURN()]) { state = GameState::MENU; }
    }
}

}  // namespace bv
