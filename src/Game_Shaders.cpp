// Game_Shaders.cpp — shader de mundo (luz/fog), pos-processamento (bloom/tonemap),
// apresentacao do frame e virtualizacao do mouse. Extraido de Game.cpp. Mesma classe Game.
#include "Game.h"
#include <raylib.h>
#include <raymath.h>
#include "rlgl.h"
#include <algorithm>
#include <cmath>
#include <string>
#include <thread>

// ── RenderTexture helpers ─────────────────────────────────────────────────────

// --- Pos-processamento ------------------------------------------------------
// Sem shader o jogo era 100% funcao fixa: cada pixel saia exatamente com a cor
// desenhada, sem faixa dinamica. Dai a sensacao de "chapado e escuro" - luz forte
// nao estourava e sombra nao tinha pe. Este passe da halo nas fontes de luz
// (bloom) e curva filmica na imagem inteira (tonemap).
void Game::initWorldShader() {
    m_worldLit = false;
    if (!FileExists("resources/shaders/world.fs")) return;
    m_shWorld = GfxShader(LoadShader("resources/shaders/world.vs", "resources/shaders/world.fs"));
    if (!m_shWorld.valid()) {
        TraceLog(LOG_WARNING, "WORLDLIT: shader nao compilou - 3D segue sem luz");
        return;
    }
    m_locLightDir  = GetShaderLocation(m_shWorld.get(), "lightDir");
    m_locLightCol  = GetShaderLocation(m_shWorld.get(), "lightColor");
    m_locAmbCol    = GetShaderLocation(m_shWorld.get(), "ambientColor");
    m_locCamPos    = GetShaderLocation(m_shWorld.get(), "camPos");
    m_locFogCol    = GetShaderLocation(m_shWorld.get(), "fogColor");
    m_locFogStart  = GetShaderLocation(m_shWorld.get(), "fogStart");
    m_locFogEnd    = GetShaderLocation(m_shWorld.get(), "fogEnd");
    m_locRim       = GetShaderLocation(m_shWorld.get(), "rimStrength");
    m_locSpecK       = GetShaderLocation(m_shWorld.get(), "specularK");
    m_locWorldPer    = GetShaderLocation(m_shWorld.get(), "worldPeriod");
    m_locNumPtLights = GetShaderLocation(m_shWorld.get(), "numPointLights");
    m_locPtLightPos  = GetShaderLocation(m_shWorld.get(), "pointLightPos");
    m_locPtLightCol  = GetShaderLocation(m_shWorld.get(), "pointLightCol");
    m_locWetness       = GetShaderLocation(m_shWorld.get(), "wetness");
    m_locContactAO     = GetShaderLocation(m_shWorld.get(), "contactAO");
    m_locLightSpaceMat = GetShaderLocation(m_shWorld.get(), "lightSpaceMatrix");
    m_locShadowMap     = GetShaderLocation(m_shWorld.get(), "shadowMap");
    m_locShadowEnabled = GetShaderLocation(m_shWorld.get(), "shadowMapEnabled");

    initShadowMap();

    if (FileExists("resources/shaders/world_inst.vs")) {
        m_shWorldInst = GfxShader(LoadShader("resources/shaders/world_inst.vs", "resources/shaders/world.fs"));
        if (m_shWorldInst.valid()) {
            m_shWorldInst.get().locs[SHADER_LOC_MATRIX_MODEL] = GetShaderLocationAttrib(m_shWorldInst.get(), "instanceTransform");
            m_instLocLightDir    = GetShaderLocation(m_shWorldInst.get(), "lightDir");
            m_instLocLightCol    = GetShaderLocation(m_shWorldInst.get(), "lightColor");
            m_instLocAmbCol      = GetShaderLocation(m_shWorldInst.get(), "ambientColor");
            m_instLocCamPos      = GetShaderLocation(m_shWorldInst.get(), "camPos");
            m_instLocFogCol      = GetShaderLocation(m_shWorldInst.get(), "fogColor");
            m_instLocFogStart    = GetShaderLocation(m_shWorldInst.get(), "fogStart");
            m_instLocFogEnd      = GetShaderLocation(m_shWorldInst.get(), "fogEnd");
            m_instLocRim         = GetShaderLocation(m_shWorldInst.get(), "rimStrength");
            m_instLocSpecK       = GetShaderLocation(m_shWorldInst.get(), "specularK");
            m_instLocWorldPer    = GetShaderLocation(m_shWorldInst.get(), "worldPeriod");
            m_instLocNumPtLights = GetShaderLocation(m_shWorldInst.get(), "numPointLights");
            m_instLocPtLightPos  = GetShaderLocation(m_shWorldInst.get(), "pointLightPos");
            m_instLocPtLightCol  = GetShaderLocation(m_shWorldInst.get(), "pointLightCol");
            m_instLocWetness     = GetShaderLocation(m_shWorldInst.get(), "wetness");
            m_instLocContactAO   = GetShaderLocation(m_shWorldInst.get(), "contactAO");
            TraceLog(LOG_INFO, "WORLDINST: instancing GPU ATIVO");
        }
    }
    m_worldLit = true;
    TraceLog(LOG_INFO, "WORLDLIT: iluminacao 3D ATIVA");
}

void Game::applyWorldShader(Model& m) const {
    if (!m_worldLit || m.materialCount <= 0) return;
    for (int i = 0; i < m.materialCount; ++i) m.materials[i].shader = m_shWorld.get();
}

void Game::applyWorldShader(GfxModel& m) const {
    if (!m.valid()) return;
    applyWorldShader(m.get());
}

void Game::updateWorldShaderUniforms() {
    if (!m_worldLit) return;
    // O sol gira com o ciclo do dia: sombra e luz mudam de lado ao longo da partida.
    float ang = worldClock * 6.2831853f;
    Vector3 ld = { -0.42f * cosf(ang) - 0.30f, -1.0f, -0.30f * sinf(ang) - 0.22f };
    float lm = sqrtf(ld.x*ld.x + ld.y*ld.y + ld.z*ld.z);
    ld = { ld.x/lm, ld.y/lm, ld.z/lm };

    Color a = lightSystem.ambientColor;
    float amb = 0.34f + (1.0f - lightSystem.ambientDark) * 0.30f;
    Vector3 ambV = { a.r/255.0f*amb, a.g/255.0f*amb, a.b/255.0f*amb };
    // luz direta puxa o matiz do ambiente, mas mais quente e mais forte de dia
    float sunK = 0.42f + worldSun * 0.40f;
    Vector3 lcV = { (a.r/255.0f*0.55f + 0.45f) * sunK,
                    (a.g/255.0f*0.62f + 0.38f) * sunK,
                    (a.b/255.0f*0.70f + 0.30f) * sunK };
    Vector3 cam = camera3D.position;
    // Fog morre na cor do CEU da fase (skyColorFor, mesma conta do ClearBackground):
    // geometria distante some exatamente no horizonte — e cada fase ganha um
    // horizonte com matiz proprio (vermelho no inferno, azul-noite na fantasma).
    Color skc = skyColorFor(currentZone);
    float sdk = 0.30f + (1.0f - lightSystem.ambientDark) * 0.50f;
    Vector3 fog = { skc.r/255.0f * sdk, skc.g/255.0f * sdk, skc.b/255.0f * sdk };
    float fs = 900.0f, fe = 2600.0f, rim = 0.30f;
    // especular sutil: so o suficiente para metal/lataria nunca ficar emba?ado
    float sk = 0.28f;
    // period = tamanho caracteristico do mundo (open-world: 950 do grid urbano;
    // mapa fixo: os tiles nao tem grid, usa 480). A fbm gera manchas coerentes
    // e SEM repeticao visivel a cada chunk.
    float per = openWorldMode && (currentZone == ZoneID::LARuins || currentZone == ZoneID::GhostCity) ? 950.0f : 480.0f;
    float contactAO = 0.35f;
    SetShaderValue(m_shWorld.get(), m_locLightDir,  &ld,             SHADER_UNIFORM_VEC3);
    SetShaderValue(m_shWorld.get(), m_locLightCol,  &lcV,            SHADER_UNIFORM_VEC3);
    SetShaderValue(m_shWorld.get(), m_locAmbCol,    &ambV,           SHADER_UNIFORM_VEC3);
    SetShaderValue(m_shWorld.get(), m_locCamPos,    &cam,            SHADER_UNIFORM_VEC3);
    SetShaderValue(m_shWorld.get(), m_locFogCol,    &fog,            SHADER_UNIFORM_VEC3);
    SetShaderValue(m_shWorld.get(), m_locFogStart,  &fs,             SHADER_UNIFORM_FLOAT);
    SetShaderValue(m_shWorld.get(), m_locFogEnd,    &fe,             SHADER_UNIFORM_FLOAT);
    SetShaderValue(m_shWorld.get(), m_locRim,       &rim,            SHADER_UNIFORM_FLOAT);
    SetShaderValue(m_shWorld.get(), m_locSpecK,     &sk,             SHADER_UNIFORM_FLOAT);
    SetShaderValue(m_shWorld.get(), m_locWorldPer,  &per,            SHADER_UNIFORM_FLOAT);
    if (m_locWetness >= 0)   SetShaderValue(m_shWorld.get(), m_locWetness,   &weatherWetness, SHADER_UNIFORM_FLOAT);
    if (m_locContactAO >= 0) SetShaderValue(m_shWorld.get(), m_locContactAO, &contactAO,      SHADER_UNIFORM_FLOAT);
    if (m_locShadowEnabled >= 0) {
        int sEn = m_shadowMapReady ? 1 : 0;
        SetShaderValue(m_shWorld.get(), m_locShadowEnabled, &sEn, SHADER_UNIFORM_INT);
        if (m_shadowMapReady && m_locLightSpaceMat >= 0) {
            SetShaderValueMatrix(m_shWorld.get(), m_locLightSpaceMat, m_lightSpaceMat);
        }
        if (m_shadowMapReady && m_locShadowMap >= 0) {
            int slot = 10;
            rlActiveTextureSlot(slot);
            rlEnableTexture(m_shadowDepthTex);
            SetShaderValue(m_shWorld.get(), m_locShadowMap, &slot, SHADER_UNIFORM_INT);
            rlActiveTextureSlot(0);
        }
    }

    // Upload up to 12 nearest active dynamic point lights into world.fs so 3D geometry
    // (asphalt, buildings, vehicles, voxels) receives real colored illumination.
    int n = 0;
    Vector4 posArr[12]{};
    Vector4 colArr[12]{};
    if (m_locNumPtLights >= 0 && m_locPtLightPos >= 0 && m_locPtLightCol >= 0) {
        struct Cand { float d2; const LightSource* l; };
        Cand cands[64];
        int cn = 0;
        const float maxD2 = 1600.0f * 1600.0f;
        for (const auto& l : lightSystem.lights) {
            if (!l.active || l.radius <= 1.0f || l.intensity <= 0.01f) continue;
            float dx = l.position.x - camera.target.x;
            float dy = l.position.y - camera.target.y;
            float d2 = dx * dx + dy * dy;
            if (d2 > maxD2) continue;
            if (cn < 64) cands[cn++] = { d2, &l };
        }
        std::sort(cands, cands + cn, [](const Cand& a, const Cand& b) { return a.d2 < b.d2; });
        n = std::min(cn, 12);
        for (int i = 0; i < n; ++i) {
            const LightSource& l = *cands[i].l;
            posArr[i] = { l.position.x, 32.0f, l.position.y, l.radius * 1.35f };
            colArr[i] = { l.color.r / 255.0f, l.color.g / 255.0f, l.color.b / 255.0f,
                          std::min(1.25f, l.intensity * 0.9f) };
        }
        SetShaderValue(m_shWorld.get(), m_locNumPtLights, &n, SHADER_UNIFORM_INT);
        if (n > 0) {
            SetShaderValueV(m_shWorld.get(), m_locPtLightPos, posArr, SHADER_UNIFORM_VEC4, n);
            SetShaderValueV(m_shWorld.get(), m_locPtLightCol, colArr, SHADER_UNIFORM_VEC4, n);
        }
    }

    if (m_shWorldInst.valid()) {
        Shader si = m_shWorldInst.get();
        if (m_instLocLightDir >= 0) SetShaderValue(si, m_instLocLightDir, &ld, SHADER_UNIFORM_VEC3);
        if (m_instLocLightCol >= 0) SetShaderValue(si, m_instLocLightCol, &lcV, SHADER_UNIFORM_VEC3);
        if (m_instLocAmbCol >= 0)   SetShaderValue(si, m_instLocAmbCol,   &ambV, SHADER_UNIFORM_VEC3);
        if (m_instLocCamPos >= 0)   SetShaderValue(si, m_instLocCamPos,   &cam, SHADER_UNIFORM_VEC3);
        if (m_instLocFogCol >= 0)   SetShaderValue(si, m_instLocFogCol,   &fog, SHADER_UNIFORM_VEC3);
        if (m_instLocFogStart >= 0) SetShaderValue(si, m_instLocFogStart, &fs, SHADER_UNIFORM_FLOAT);
        if (m_instLocFogEnd >= 0)   SetShaderValue(si, m_instLocFogEnd,   &fe, SHADER_UNIFORM_FLOAT);
        if (m_instLocRim >= 0)      SetShaderValue(si, m_instLocRim,      &rim, SHADER_UNIFORM_FLOAT);
        if (m_instLocSpecK >= 0)    SetShaderValue(si, m_instLocSpecK,    &sk, SHADER_UNIFORM_FLOAT);
        if (m_instLocWorldPer >= 0) SetShaderValue(si, m_instLocWorldPer, &per, SHADER_UNIFORM_FLOAT);
        if (m_instLocWetness >= 0)  SetShaderValue(si, m_instLocWetness,  &weatherWetness, SHADER_UNIFORM_FLOAT);
        if (m_instLocContactAO >= 0) SetShaderValue(si, m_instLocContactAO, &contactAO, SHADER_UNIFORM_FLOAT);
        if (m_instLocNumPtLights >= 0) {
            SetShaderValue(si, m_instLocNumPtLights, &n, SHADER_UNIFORM_INT);
            if (n > 0 && m_instLocPtLightPos >= 0 && m_instLocPtLightCol >= 0) {
                SetShaderValueV(si, m_instLocPtLightPos, posArr, SHADER_UNIFORM_VEC4, n);
                SetShaderValueV(si, m_instLocPtLightCol, colArr, SHADER_UNIFORM_VEC4, n);
            }
        }
    }
}

void Game::initShadowMap() {
    m_shadowMapReady = false;
    if (!FileExists("resources/shaders/shadow_depth.vs") || !FileExists("resources/shaders/shadow_depth.fs")) {
        return;
    }
    m_shShadowDepth = GfxShader(LoadShader("resources/shaders/shadow_depth.vs", "resources/shaders/shadow_depth.fs"));
    if (!m_shShadowDepth.valid()) return;

    m_shadowFbo = rlLoadFramebuffer();
    if (m_shadowFbo == 0) { m_shShadowDepth.reset(); return; }
    rlEnableFramebuffer(m_shadowFbo);
    m_shadowDepthTex = rlLoadTextureDepth(1024, 1024, false);
    rlFramebufferAttach(m_shadowFbo, m_shadowDepthTex, RL_ATTACHMENT_DEPTH, RL_ATTACHMENT_TEXTURE2D, 0);
    if (rlFramebufferComplete(m_shadowFbo)) {
        m_shadowMapReady = true;
        TraceLog(LOG_INFO, "SHADOWMAP: direcional 1024x1024 PCF 3x3 ATIVO");
    } else {
        rlUnloadTexture(m_shadowDepthTex);
        rlUnloadFramebuffer(m_shadowFbo);
        m_shadowDepthTex = 0;
        m_shadowFbo = 0;
        m_shShadowDepth.reset();
        TraceLog(LOG_WARNING, "SHADOWMAP: FBO incompleto - fallback sem sombras");
    }
    rlDisableFramebuffer();
}

void Game::renderShadowPass() {
    if (!m_shadowMapReady || !m_shShadowDepth.valid()) return;

    // Flush any queued 2D background draws before switching FBO & matrices
    rlDrawRenderBatchActive();
    Matrix savedProj = rlGetMatrixProjection();
    Matrix savedMV   = rlGetMatrixModelview();

    float ang = worldClock * 6.2831853f;
    Vector3 lightDir = Vector3Normalize({ -0.42f * cosf(ang) - 0.30f, -1.0f, -0.30f * sinf(ang) - 0.22f });
    Vector3 center = { camera.target.x, 0.0f, camera.target.y };
    Vector3 lightPos = Vector3Subtract(center, Vector3Scale(lightDir, 850.0f));

    Matrix lightView = MatrixLookAt(lightPos, center, { 0.0f, 1.0f, 0.0f });
    float orthoSize = 720.0f;
    Matrix lightProj = MatrixOrtho(-orthoSize, orthoSize, -orthoSize, orthoSize, 50.0f, 1900.0f);
    m_lightSpaceMat = MatrixMultiply(lightView, lightProj);

    rlEnableFramebuffer(m_shadowFbo);
    rlViewport(0, 0, 1024, 1024);
    rlClearScreenBuffers();
    rlEnableDepthTest();
    rlSetMatrixProjection(lightProj);
    rlSetMatrixModelview(lightView);

    BeginShaderMode(m_shShadowDepth.get());
    // Cast shadows from player, nearby enemies, and destructibles
    DrawCube({ player.position.x, 22.0f, player.position.y }, 18.0f, 44.0f, 18.0f, WHITE);
    for (const auto& e : enemies) {
        if (e.isDead()) continue;
        if (std::fabs(e.position.x - center.x) > orthoSize || std::fabs(e.position.y - center.z) > orthoSize) continue;
        float h = e.isBoss() ? 70.0f : (e.type == EnemyType::Tank ? 48.0f : 36.0f);
        DrawCube({ e.position.x, h * 0.5f, e.position.y }, e.radius * 1.4f, h, e.radius * 1.4f, WHITE);
    }
    for (const auto& p : destructibles.props) {
        if (p.destroyed) continue;
        if (std::fabs(p.position.x - center.x) > orthoSize || std::fabs(p.position.y - center.z) > orthoSize) continue;
        DrawCube({ p.position.x, 14.0f, p.position.y }, p.radius * 1.4f, 28.0f, p.radius * 1.4f, WHITE);
    }
    rlDrawRenderBatchActive();
    EndShaderMode();

    rlDisableDepthTest();
    rlDisableFramebuffer();
    // Restore matrices and active texture slot 0 before BeginTextureMode(gameTarget)
    rlSetMatrixProjection(savedProj);
    rlSetMatrixModelview(savedMV);
    rlActiveTextureSlot(0);
}

void Game::unloadShadowMap() {
    if (m_shadowDepthTex != 0) { rlUnloadTexture(m_shadowDepthTex); m_shadowDepthTex = 0; }
    if (m_shadowFbo != 0) { rlUnloadFramebuffer(m_shadowFbo); m_shadowFbo = 0; }
    m_shShadowDepth.reset();
    m_shadowMapReady = false;
}

void Game::initPostFX() {
    m_postFX = false;
    if (!FileExists("resources/shaders/grade.fs")) {
        TraceLog(LOG_WARNING, "POSTFX: resources/shaders ausente - seguindo sem bloom");
        return;
    }
    m_shBright = GfxShader(LoadShader(0, "resources/shaders/bloom_bright.fs"));
    m_shBlur   = GfxShader(LoadShader(0, "resources/shaders/blur.fs"));
    m_shGrade  = GfxShader(LoadShader(0, "resources/shaders/grade.fs"));
    if (!m_shBright.valid() || !m_shBlur.valid() || !m_shGrade.valid()) {
        TraceLog(LOG_WARNING, "POSTFX: shader nao compilou - seguindo sem bloom");
        unloadPostFX();
        return;
    }
    m_locThreshold  = GetShaderLocation(m_shBright.get(), "threshold");
    m_locKnee       = GetShaderLocation(m_shBright.get(), "knee");
    m_locBlurDir    = GetShaderLocation(m_shBlur.get(),   "direction");
    m_locBloomTex   = GetShaderLocation(m_shGrade.get(),  "texture1");
    m_locBloomStr   = GetShaderLocation(m_shGrade.get(),  "bloomStrength");
    m_locExposure   = GetShaderLocation(m_shGrade.get(),  "exposure");
    m_locSaturation = GetShaderLocation(m_shGrade.get(),  "saturation");
    m_locContrast   = GetShaderLocation(m_shGrade.get(),  "contrast");

    // 1/4 de resolucao: o borrao e largo de proposito, resolucao cheia so custaria
    // fillrate. BILINEAR e o que faz o halo subir de escala liso, sem serrilha.
    m_bloomA = GfxRenderTexture(LoadRenderTexture(screenWidth / 4, screenHeight / 4));
    m_bloomB = GfxRenderTexture(LoadRenderTexture(screenWidth / 4, screenHeight / 4));
    SetTextureFilter(m_bloomA.get().texture, TEXTURE_FILTER_BILINEAR);
    SetTextureFilter(m_bloomB.get().texture, TEXTURE_FILTER_BILINEAR);
    SetTextureWrap(m_bloomA.get().texture, TEXTURE_WRAP_CLAMP);
    SetTextureWrap(m_bloomB.get().texture, TEXTURE_WRAP_CLAMP);

    float thr = 0.62f, knee = 0.30f;
    SetShaderValue(m_shBright.get(), m_locThreshold, &thr,  SHADER_UNIFORM_FLOAT);
    SetShaderValue(m_shBright.get(), m_locKnee,      &knee, SHADER_UNIFORM_FLOAT);
    // Com tonemap no fim da cadeia a cena NAO precisa mais ser desenhada clara:
    // exposicao perto de 1.0 + contraste alto = pretos com pe e ilhas de luz
    // (o visual do genero), em vez do cinza chapado de antes.
    float bs = 1.15f, ex = 1.06f, sat = 1.28f, con = 1.16f;
    SetShaderValue(m_shGrade.get(), m_locBloomStr,   &bs,  SHADER_UNIFORM_FLOAT);
    SetShaderValue(m_shGrade.get(), m_locExposure,   &ex,  SHADER_UNIFORM_FLOAT);
    SetShaderValue(m_shGrade.get(), m_locSaturation, &sat, SHADER_UNIFORM_FLOAT);
    SetShaderValue(m_shGrade.get(), m_locContrast,   &con, SHADER_UNIFORM_FLOAT);
    m_postFX = true;
    TraceLog(LOG_INFO, "POSTFX: bloom + tonemap ATIVO");
}

void Game::unloadPostFX() {
    m_shBright.reset();
    m_shBlur.reset();
    m_shGrade.reset();
    m_bloomA.reset();
    m_bloomB.reset();
    m_postFX = false;
}

void Game::presentFrame() const {
    int sw = GetScreenWidth(), sh = GetScreenHeight();
    float scaleX = (float)sw / screenWidth;
    float scaleY = (float)sh / screenHeight;
    float scale  = scaleX < scaleY ? scaleX : scaleY;
    float drawW  = screenWidth  * scale;
    float drawH  = screenHeight * scale;
    float drawX  = (sw - drawW) * 0.5f;
    float drawY  = (sh - drawH) * 0.5f;
    Rectangle srcFull = { 0.f, 0.f, (float)screenWidth, -(float)screenHeight };
    Rectangle dstFull = { drawX, drawY, drawW, drawH };

    if (m_postFX) {
        // 1) BRILHO: extrai so os pixels acima do threshold, ja em 1/4 de res.
        Rectangle bDst = { 0.f, 0.f, (float)m_bloomA.get().texture.width,
                                     (float)m_bloomA.get().texture.height };
        BeginTextureMode(m_bloomA.get());
            ClearBackground(BLACK);
            BeginShaderMode(m_shBright.get());
                DrawTexturePro(gameTarget.get().texture, srcFull, bDst, {0,0}, 0.0f, WHITE);
            EndShaderMode();
        EndTextureMode();

        // 2) BORRAO em duas passadas (separavel): horizontal A->B, vertical B->A.
        Rectangle bSrc = { 0.f, 0.f, (float)m_bloomA.get().texture.width,
                                    -(float)m_bloomA.get().texture.height };
        Vector2 dirH = { 1.0f / (float)m_bloomA.get().texture.width, 0.0f };
        Vector2 dirV = { 0.0f, 1.0f / (float)m_bloomA.get().texture.height };
        BeginTextureMode(m_bloomB.get());
            ClearBackground(BLACK);
            SetShaderValue(m_shBlur.get(), m_locBlurDir, &dirH, SHADER_UNIFORM_VEC2);
            BeginShaderMode(m_shBlur.get());
                DrawTexturePro(m_bloomA.get().texture, bSrc, bDst, {0,0}, 0.0f, WHITE);
            EndShaderMode();
        EndTextureMode();
        BeginTextureMode(m_bloomA.get());
            ClearBackground(BLACK);
            SetShaderValue(m_shBlur.get(), m_locBlurDir, &dirV, SHADER_UNIFORM_VEC2);
            BeginShaderMode(m_shBlur.get());
                DrawTexturePro(m_bloomB.get().texture, bSrc, bDst, {0,0}, 0.0f, WHITE);
            EndShaderMode();
        EndTextureMode();

        // 3) COMPOSICAO: cena + halo, tonemap filmico, contraste e saturacao.
        // CRITICAL (Raylib 5.5): SetShaderValueTexture MUST be called INSIDE
        // BeginShaderMode, because BeginShaderMode -> rlSetShader -> rlDrawRenderBatch()
        // zeroes RLGL.State.activeTextureId[0..3] (rlgl.h:3116).
        BeginDrawing();
            ClearBackground(BLACK);
            BeginShaderMode(m_shGrade.get());
                SetShaderValueTexture(m_shGrade.get(), m_locBloomTex, m_bloomA.get().texture);
                DrawTexturePro(gameTarget.get().texture, srcFull, dstFull, {0,0}, 0.0f, WHITE);
            EndShaderMode();
        EndDrawing();
    } else {
        BeginDrawing();
        ClearBackground(BLACK);
        DrawTexturePro(gameTarget.get().texture, srcFull, dstFull, {0, 0}, 0.0f, WHITE);
        EndDrawing();
    }
    // TEMP-SHOT: no autotest, salva um frame a cada 30s p/ inspecao visual.
    // 10 shots x 30s cobrem ~300s de run = fases 1-4 (antes 10s = so a fase 1).
    // TEM que ser DEPOIS de EndDrawing — antes, o framebuffer ainda esta preto.
    if (botController.autoTest) {
        // lastShot/shotN sao MEMBROS (eram static de funcao — nao resetavam
        // entre partidas e as screenshots paravam de sair na segunda run).
        double now = GetTime();
        if (now - lastShot > 30.0 && now > 8.0 && shotN < 10) {
            lastShot = now;
            // TakeScreenshot SINCRONO derrubava 1 frame p/ ~6 FPS a cada 10s:
            // o readback da tela e barato, mas o encode PNG (stb) de um frame
            // inteiro custa 110-180ms na main thread. Agora so o readback fica
            // aqui (contexto GL); o encode+gravacao vao pra uma thread auxiliar.
            std::string fn = TextFormat("shot_%02d.png", shotN++);
            Image img = LoadImageFromScreen();
            // Raylib 5.5 LoadImageFromScreen() over-reads render.width*scale.x on HiDPI
            // displays (e.g. 1920x1080 at 150% DPI while content fills bottom-left 1280x720).
            if (img.width > sw || img.height > sh) {
                int cw = (sw < img.width)  ? sw : img.width;
                int ch = (sh < img.height) ? sh : img.height;
                int cy = img.height - ch;
                if (cy < 0) cy = 0;
                ImageCrop(&img, Rectangle{0.0f, (float)cy, (float)cw, (float)ch});
            }
            // Prune any already-finished handles would require a flag; store and join in ~Game().
            m_shotThreads.emplace_back([img, fn]() mutable {
                ExportImage(img, fn.c_str());
                UnloadImage(img);
            });
        }
    }
}

Vector2 Game::virtualizeMousePos(Vector2 m) const {
    int sw = GetScreenWidth(), sh = GetScreenHeight();
    if (sw <= 0 || sh <= 0) return {0.0f, 0.0f};
    float scaleX = (float)sw / screenWidth;
    float scaleY = (float)sh / screenHeight;
    float scale  = scaleX < scaleY ? scaleX : scaleY;
    if (scale <= 0.0001f) return {0.0f, 0.0f};
    float drawX  = (sw - screenWidth  * scale) * 0.5f;
    float drawY  = (sh - screenHeight * scale) * 0.5f;
    return {(m.x - drawX) / scale, (m.y - drawY) / scale};
}

