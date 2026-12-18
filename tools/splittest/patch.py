# patch.py main.cpp: adds the test to a copy of the mod (NOPOP=1: without the nearer-camera fixes)
import os, sys
p = sys.argv[1]; s = open(p).read()
def rep(a, b, n=1):
    global s
    assert s.count(a) == n, (s.count(a), a)
    s = s.replace(a, b)
rep('// ---- creation ----', 'static bool testSeparate();\nvoid* tScreen;\n// ---- creation ----')
rep('void* sDrawContext;', 'void* sDrawContext;\n    u32 tF;')
rep('extern "C" void hkMain() {\n', ''.join('#define ' + d.replace('=', ' ', 1) + '\n' for d in os.environ.get('DEFS', '').split()) + '#include "test.inc"\nextern "C" void hkMain() {\n    installTest();\n')
rep('sSeparate = orig(sceneObjHolder)', 'orig(sceneObjHolder); sSeparate = testSeparate()')
rep('HkTrampoline changeStageHook = [](TrampolineStatic(), void* gameData, void* scene) -> bool {', '''HkTrampoline changeStageHook = [](TrampolineStatic(), void* gameData, void* scene) -> bool {
    static int calls;
    if (++calls % 200 == 0) log("2p: TEST change stage: scene %d leave %d p1 in %d p2 at %.0f %.0f %.0f in %d\\n", scene == sScene, sLeave[0], sP2InPlay && smoIsInChangeStageArea(sP1.actor, nullptr), smoGetTrans(sP2.actor)[0], smoGetTrans(sP2.actor)[1], smoGetTrans(sP2.actor)[2], smoIsInChangeStageArea(sP2.actor, nullptr));''')
rep('struct Throw {', 'extern "C" void smoGetLifeMaxUp(void* actor) SMO(_ZN16GameDataFunction16getLifeMaxUpItemEPKN2al9LiveActorE);\n    extern "C" void smoChangeStageInfoCtor(void* info, const void* gameData, const char* id, const char* stage, bool, int scenario, int) SMO(_ZN15ChangeStageInfoC1EPK14GameDataHolderPKcS4_biNS_15SubScenarioTypeE);\n    extern "C" bool smoTryChangeStage(void* gameData, const void* info) SMO(_ZN16GameDataFunction18tryChangeNextStageE20GameDataHolderWriterPK15ChangeStageInfo);\n    struct Throw {')
o = "    clearTexture(field<void*>(drawContext, 0xc0), static_cast<u8*>(screen) + off::cTextureNvn, nullptr, &divider, black, 0xf);"
if not os.environ.get('PLAIN'):
    rep(o, o + """
    tF++;       // the frame's number, in the divider
    for (int i = 0; i < 12; i++) { const float w[4] = { 1, 1, 1, 1 }; Region r = { viewWidth, height / 12 * i, 0, width - viewWidth * 2, height / 12, 1 };
        clearTexture(field<void*>(drawContext, 0xc0), static_cast<u8*>(screen) + off::cTextureNvn, nullptr, &r, (tF >> i) & 1 ? w : black, 0xf); }""")
if os.environ.get('NOPOP'):
    rep('return sSplit && sCameras && sViews[0][0];', 'return false;')
open(p, 'w').write(s)
m = os.path.join(os.path.dirname(p), 'menu.cpp'); s = open(m).read()
rep('namespace {', 'bool tMenuUp(int player) __attribute__((weak));\nnamespace {')
rep('if (ports[i] > -2 && smoIsPadTriggerUp(ports[i]))', 'if (ports[i] > -2 && (tMenuUp ? tMenuUp(i) : smoIsPadTriggerUp(ports[i])))')
open(m, 'w').write(s)
