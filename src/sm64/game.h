// Game (SMO 1.0.0 main) and SDK functions the SM64 mod calls, declared by their exported (mangled) names.
// Every name here is listed in syms/sm64/*.sym so sail can resolve it. Objects are passed as void*: only the
// player's raw field offsets are used, the same ones as in the recompiled build.
#pragma once

#include <cstddef>
#include <cstdint>

#define SMO_SYM(name) asm(#name)

extern "C" {

// al input
bool smo_isPadHoldA(int port) SMO_SYM(_ZN2al10isPadHoldAEi);
bool smo_isPadHoldB(int port) SMO_SYM(_ZN2al10isPadHoldBEi);
bool smo_isPadHoldX(int port) SMO_SYM(_ZN2al10isPadHoldXEi);
bool smo_isPadHoldY(int port) SMO_SYM(_ZN2al10isPadHoldYEi);
bool smo_isPadHoldZL(int port) SMO_SYM(_ZN2al11isPadHoldZLEi);
bool smo_isPadHoldZR(int port) SMO_SYM(_ZN2al11isPadHoldZREi);
bool smo_isPadHoldL(int port) SMO_SYM(_ZN2al10isPadHoldLEi);
bool smo_isPadHoldR(int port) SMO_SYM(_ZN2al10isPadHoldREi);
bool smo_isPadTypeJoySingle(int port) SMO_SYM(_ZN2al18isPadTypeJoySingleEi);
bool smo_isPadTriggerDown(int port) SMO_SYM(_ZN2al16isPadTriggerDownEi);
bool smo_isPadTriggerUp(int port) SMO_SYM(_ZN2al14isPadTriggerUpEi);
bool smo_isPadTriggerLeft(int port) SMO_SYM(_ZN2al16isPadTriggerLeftEi);
bool smo_isSwingAnyHand(const void* analyzer) SMO_SYM(_ZNK2al23JoyPadAccelPoseAnalyzer14isSwingAnyHandEv);
bool smo_isPadTriggerX(int port) SMO_SYM(_ZN2al13isPadTriggerXEi);
bool smo_isEquipmentNoCapThrow(const void* user) SMO_SYM(_ZN23PlayerEquipmentFunction21isEquipmentNoCapThrowEPK19PlayerEquipmentUser);
bool smo_isPadTriggerY(int port) SMO_SYM(_ZN2al13isPadTriggerYEi);
bool smo_isPadTriggerA(int port) SMO_SYM(_ZN2al13isPadTriggerAEi);
bool smo_isPadTriggerB(int port) SMO_SYM(_ZN2al13isPadTriggerBEi);
bool smo_isPadTriggerRight(int port) SMO_SYM(_ZN2al17isPadTriggerRightEi);
bool smo_isPadRepeatUp(int port) SMO_SYM(_ZN2al13isPadRepeatUpEi);
bool smo_isPadRepeatDown(int port) SMO_SYM(_ZN2al15isPadRepeatDownEi);
bool smo_isPadRepeatLeft(int port) SMO_SYM(_ZN2al15isPadRepeatLeftEi);
bool smo_isPadRepeatRight(int port) SMO_SYM(_ZN2al16isPadRepeatRightEi);
bool smo_isPlayerHack(const void* player) SMO_SYM(_ZN2rs12isPlayerHackEPKN2al9LiveActorE);
bool smo_hackCapIsPutOn(const void* cap) SMO_SYM(_ZNK7HackCap7isPutOnEv);
bool smo_hackCapIsHide(const void* cap) SMO_SYM(_ZNK7HackCap6isHideEv);    // put away: on his head, or he has none
bool smo_isEnableCap(void* accessor) SMO_SYM(_ZN16GameDataFunction11isEnableCapE22GameDataHolderAccessor);   // met Cappy, not stolen
bool smo_hackCapIsFlying(const void* cap) SMO_SYM(_ZNK7HackCap8isFlyingEv);
void smo_hackCapRequestReturn(void* cap, bool* out) SMO_SYM(_ZN7HackCap13requestReturnEPb);
bool smo_isActiveDemo(const void* actor) SMO_SYM(_ZN2rs12isActiveDemoEPKN2al9LiveActorE);
bool smo_isPlayerDeadStatus(const void* player) SMO_SYM(_ZN14PlayerFunction18isPlayerDeadStatusEPKN2al9LiveActorE);
void smo_damageKeeperDead(void* keeper) SMO_SYM(_ZN18PlayerDamageKeeper4deadEv);
void smo_setNerve(void* user, const void* nerve) SMO_SYM(_ZN2al8setNerveEPNS_9IUseNerveEPKNS_5NerveE);
void smo_oxygenRecovery(void* oxygen) SMO_SYM(_ZN12PlayerOxygen8recoveryEv);
void smo_showPane(void* layout, const char* pane) SMO_SYM(_ZN2al8showPaneEPNS_10IUseLayoutEPKc);
void smo_hidePane(void* layout, const char* pane) SMO_SYM(_ZN2al8hidePaneEPNS_10IUseLayoutEPKc);
void smo_setPaneLocalTrans(void* layout, const char* pane, const float* xy) SMO_SYM(_ZN2al17setPaneLocalTransEPNS_10IUseLayoutEPKcRKN4sead7Vector2IfEE);
void smo_validateHitSensor(void* actor, const char* name) SMO_SYM(_ZN2al17validateHitSensorEPNS_9LiveActorEPKc);
void smo_invalidateHitSensor(void* actor, const char* name) SMO_SYM(_ZN2al19invalidateHitSensorEPNS_9LiveActorEPKc);
void smo_setSensorRadius(void* actor, const char* name, float radius) SMO_SYM(_ZN2al15setSensorRadiusEPNS_9LiveActorEPKcf);
void smo_setSensorFollowPosOffset(void* actor, const char* name, const float* offset) SMO_SYM(_ZN2al24setSensorFollowPosOffsetEPNS_9LiveActorEPKcRKN4sead7Vector3IfEE);
bool smo_sendMsgBlowObjAttack(void* to, void* from) SMO_SYM(_ZN2rs20sendMsgBlowObjAttackEPN2al9HitSensorES2_);
bool smo_sendMsgCapAttack(void* to, void* from) SMO_SYM(_ZN2rs16sendMsgCapAttackEPN2al9HitSensorES2_);
bool smo_sendMsgPlayerSpinAttack(void* to, void* from, void* combo) SMO_SYM(_ZN2al23sendMsgPlayerSpinAttackEPNS_9HitSensorES1_PNS_12ComboCounterE);
bool smo_isActiveDemoWithPlayer(const void* actor) SMO_SYM(_ZN2rs22isActiveDemoWithPlayerEPKN2al9LiveActorE);
const float* smo_getQuat(const void* actor) SMO_SYM(_ZN2al7getQuatEPKNS_9LiveActorE);
bool smo_calcFindWaterSurface(float* pos, float* normal, const void* actor, const float* at, const float* dir, float dist) SMO_SYM(_ZN2al20calcFindWaterSurfaceEPN4sead7Vector3IfEES3_PKNS_9LiveActorERKS2_S8_f);
const float* smo_getSensorPos(const void* sensor) SMO_SYM(_ZN2al12getSensorPosEPKNS_9HitSensorE);
float smo_getSensorRadius(const void* sensor) SMO_SYM(_ZN2al15getSensorRadiusEPKNS_9HitSensorE);
const float* smo_getCameraPos(const void* iUseCamera, int index) SMO_SYM(_ZN2al12getCameraPosEPKNS_10IUseCameraEi);

// PlayerInput::calcMoveInput(sead::Vector3f* out, const sead::Vector3f& up) const
void smo_calcMoveInput(const void* input, float* out, const float* up)
    SMO_SYM(_ZNK11PlayerInput13calcMoveInputEPN4sead7Vector3IfEERKS2_);

// actor pose
const float* smo_getTrans(const void* actor) SMO_SYM(_ZN2al8getTransEPKNS_9LiveActorE);
void smo_setTrans(void* actor, const float* trans) SMO_SYM(_ZN2al8setTransEPNS_9LiveActorERKN4sead7Vector3IfEE);
void smo_setQuat(void* actor, const float* quat) SMO_SYM(_ZN2al7setQuatEPNS_9LiveActorERKN4sead4QuatIfEE);
void smo_setVelocityZero(void* actor) SMO_SYM(_ZN2al15setVelocityZeroEPNS_9LiveActorE);
void* smo_getSensorHost(const void* sensor) SMO_SYM(_ZN2al13getSensorHostEPKNS_9HitSensorE);
void smo_setVelocity(void* actor, const float* v) SMO_SYM(_ZN2al11setVelocityEPNS_9LiveActorERKN4sead7Vector3IfEE);
void smo_calcFrontDir(float* out, const void* actor) SMO_SYM(_ZN2al12calcFrontDirEPN4sead7Vector3IfEEPKNS_9LiveActorE);
void smo_makeActorAlive(void* actor) SMO_SYM(_ZN2al9LiveActor14makeActorAliveEv);
void smo_hideModelIfShow(void* actor) SMO_SYM(_ZN2al15hideModelIfShowEPNS_9LiveActorE);
void smo_showModelIfHide(void* actor) SMO_SYM(_ZN2al15showModelIfHideEPNS_9LiveActorE);
const char* smo_getName(const void* actor) SMO_SYM(_ZNK2al9LiveActor7getNameEv);

// collision queries (on the actor's al::IUseCollision base)
// every valid CollisionParts near a sphere, and every triangle of one near a box (in its own space): the delegates are
// sead::IDelegate1 / IDelegate2, whose first virtual function is the call
void smo_searchCollisionParts(const void* coll, const float* center, float radius, void* delegate1, const void* partsFilter)
    SMO_SYM(_ZN15alCollisionUtil20searchCollisionPartsEPKN2al13IUseCollisionERKN4sead7Vector3IfEEfRNS4_10IDelegate1IPNS0_14CollisionPartsEEEPKNS0_24CollisionPartsFilterBaseE);
void smo_searchPrismMinMax(void* kclServer, const float* min, const float* max, void* delegate2)
    SMO_SYM(_ZN2al16KCollisionServer17searchPrismMinMaxERKN4sead7Vector3IfEES5_RNS1_10IDelegate2IPKNS_11KCPrismDataEPKNS_13KCPrismHeaderEEE);
void smo_triFillData(void* tri, const void* parts, const void* prism, const void* header)
    SMO_SYM(_ZN2al8Triangle8fillDataERKNS_14CollisionPartsEPKNS_11KCPrismDataEPKNS_13KCPrismHeaderE);
bool smo_checkStrikeArrow(const void* coll, const float* start, const float* dir, const void* partsFilter, const void* triFilter)
    SMO_SYM(_ZN15alCollisionUtil16checkStrikeArrowEPKN2al13IUseCollisionERKN4sead7Vector3IfEES8_PKNS0_24CollisionPartsFilterBaseEPKNS0_18TriangleFilterBaseE);
uint32_t smo_getStrikeArrowInfoNum(const void* coll) SMO_SYM(_ZN15alCollisionUtil21getStrikeArrowInfoNumEPKN2al13IUseCollisionE);
void* smo_getStrikeArrowInfo(const void* coll, uint32_t i) SMO_SYM(_ZN15alCollisionUtil18getStrikeArrowInfoEPKN2al13IUseCollisionEj);

// al::Triangle (a HitInfo starts with one): positions and normal are computed on request
const float* smo_triCalcPos(void* tri, int k) SMO_SYM(_ZN2al8Triangle13calcAndGetPosEi);
const float* smo_triCalcNormal(void* tri) SMO_SYM(_ZN2al8Triangle20calcAndGetFaceNormalEv);
void* smo_triHostActor(const void* tri) SMO_SYM(_ZNK2al8Triangle12getHostActorEv);

// al::DynamicDrawActor, the engine's immediate-mode mesh actor
void* smo_createDynamicDrawActor(const void* initInfo, int vertexCount, const char* archive, bool unk)
    SMO_SYM(_ZN2rs22createDynamicDrawActorERKN2al13ActorInitInfoEiPKcb);
void smo_ddBegin(void* dd) SMO_SYM(_ZN2al16DynamicDrawActor5beginEv);
void smo_ddNormal(void* dd, const float* n) SMO_SYM(_ZN2al16DynamicDrawActor6normalERKN4sead7Vector3IfEE);
void smo_ddColor(void* dd, const float* rgba) SMO_SYM(_ZN2al16DynamicDrawActor5colorERKN4sead7Color4fE);
void smo_ddTexCoord(void* dd, const float* uv, int set) SMO_SYM(_ZN2al16DynamicDrawActor8texCoordERKN4sead7Vector2IfEEi);
void smo_ddVertex(void* dd, const float* v) SMO_SYM(_ZN2al16DynamicDrawActor6vertexERKN4sead7Vector3IfEE);
void smo_ddEnd(void* dd) SMO_SYM(_ZN2al16DynamicDrawActor3endEv);
const float* smo_getLeftStick(int port) SMO_SYM(_ZN2al12getLeftStickEi);
int smo_getPlayerControllerPort(int player) SMO_SYM(_ZN2al23getPlayerControllerPortEi);   // 2P: player 1 is 0, player 2 is 1

// the 2P body (SM64 Mario's own sensors, on an actor of his own)
void smo_actorInitHitSensor(void* actor, int count) SMO_SYM(_ZN2al9LiveActor13initHitSensorEi);
void* smo_addHitSensor(void* actor, const void* initInfo, const char* name, uint32_t type, float radius, uint16_t maxCount,
                       const float* offset)
    SMO_SYM(_ZN2al12addHitSensorEPNS_9LiveActorERKNS_13ActorInitInfoEPKcjftRKN4sead7Vector3IfEE);
void smo_killActor(void* actor) SMO_SYM(_ZN2al9LiveActor4killEv);
bool smo_sendMsgPlayerItemGetAll(void* to, void* from) SMO_SYM(_ZN2rs23sendMsgPlayerItemGetAllEPN2al9HitSensorES2_);
bool smo_isMsgPlayerDamage(const void* msg) SMO_SYM(_ZN2rs17isMsgPlayerDamageEPKN2al9SensorMsgE);
bool smo_isMsgPlayerDamageBlowDown(const void* msg) SMO_SYM(_ZN2rs25isMsgPlayerDamageBlowDownEPKN2al9SensorMsgE);
bool smo_isMsgEnemyAttackFire(const void* msg) SMO_SYM(_ZN2al20isMsgEnemyAttackFireEPKNS_9SensorMsgE);
bool smo_isMsgExplosion(const void* msg) SMO_SYM(_ZN2al14isMsgExplosionEPKNS_9SensorMsgE);
bool smo_isMsgFireDamageAll(const void* msg) SMO_SYM(_ZN2rs18isMsgFireDamageAllEPKN2al9SensorMsgE);
bool smo_isMsgPoisonDamageAll(const void* msg) SMO_SYM(_ZN2rs20isMsgPoisonDamageAllEPKN2al9SensorMsgE);
bool smo_isMsgEnemyAttackFireCollision(const void* msg) SMO_SYM(_ZN2rs29isMsgEnemyAttackFireCollisionEPKN2al9SensorMsgE);   // sead::Vector2f: right +x, up +y
// Odyssey's music (al::IUseAudioKeeper: LiveActor + 16)
void smo_pauseActiveBgm(const void* audioUser, int fadeFrames) SMO_SYM(_ZN2al14pauseActiveBgmEPKNS_15IUseAudioKeeperEi);
void smo_resumeActiveBgm(const void* audioUser, int fadeFrames) SMO_SYM(_ZN2al15resumeActiveBgmEPKNS_15IUseAudioKeeperEi);
bool smo_isPauseActiveBgm(const void* audioUser) SMO_SYM(_ZN2al16isPauseActiveBgmEPKNS_15IUseAudioKeeperE);
// moon demos: an ordinary moon (or an 8-bit one), a story moon, a multi moon
bool smo_isActiveDemoShineGet(const void* actor) SMO_SYM(_ZN2rs20isActiveDemoShineGetEPKN2al9LiveActorE);
bool smo_isActiveDemoShineMainGet(const void* actor) SMO_SYM(_ZN2rs24isActiveDemoShineMainGetEPKN2al9LiveActorE);
bool smo_isActiveDemoShineGrandGet(const void* actor) SMO_SYM(_ZN2rs25isActiveDemoShineGrandGetEPKN2al9LiveActorE);
// something holds the player (a pipe, a cannon...)
void* smo_getPlayerPuppet(void* player) SMO_SYM(_ZN19PlayerActorHakoniwa15getPlayerPuppetEv);
bool smo_puppetIsBinding(const void* puppet) SMO_SYM(_ZNK12PlayerPuppet9isBindingEv);

// the world (GameDataHolderAccessor: one pointer, passed by value)
void smo_makeGameDataAccessor(void** out, const void* sceneObjHolder) SMO_SYM(_ZN22GameDataHolderAccessorC1EPKN2al18IUseSceneObjHolderE);
int smo_getCurrentWorldId(void* accessor) SMO_SYM(_ZN16GameDataFunction17getCurrentWorldIdE22GameDataHolderAccessor);
const char* smo_getWorldDevelopName(void* accessor, int world) SMO_SYM(_ZN16GameDataFunction19getWorldDevelopNameE22GameDataHolderAccessori);

// hit sensors and attack messages
bool smo_isSensorEnemyBody(const void* s) SMO_SYM(_ZN2al17isSensorEnemyBodyEPKNS_9HitSensorE);
bool smo_isSensorEnemy(const void* s) SMO_SYM(_ZN2al13isSensorEnemyEPKNS_9HitSensorE);
bool smo_isSensorMapObj(const void* s) SMO_SYM(_ZN2al14isSensorMapObjEPKNS_9HitSensorE);
bool smo_sendMsgPlayerHipDrop(void* to, void* from, void* combo) SMO_SYM(_ZN2al20sendMsgPlayerHipDropEPNS_9HitSensorES1_PNS_12ComboCounterE);
bool smo_sendMsgPlayerObjHipDrop(void* to, void* from, void* combo) SMO_SYM(_ZN2al23sendMsgPlayerObjHipDropEPNS_9HitSensorES1_PNS_12ComboCounterE);
bool smo_sendMsgPlayerObjHipDropReflect(void* to, void* from, void* combo)
    SMO_SYM(_ZN2al30sendMsgPlayerObjHipDropReflectEPNS_9HitSensorES1_PNS_12ComboCounterE);
bool smo_sendMsgPlayerReflectOrTrample(void* to, void* from, void* combo)
    SMO_SYM(_ZN2al29sendMsgPlayerReflectOrTrampleEPNS_9HitSensorES1_PNS_12ComboCounterE);
bool smo_isMsgPlayerJumpRequestAll(const void* msg) SMO_SYM(_ZN2rs25isMsgPlayerJumpRequestAllEPKN2al9SensorMsgE);
bool smo_isMsgRequestPlayerSpinJump(const void* msg) SMO_SYM(_ZN2rs26isMsgRequestPlayerSpinJumpEPKN2al9SensorMsgE);
bool smo_sendMsgPlayerFloorTouch(void* to, void* from) SMO_SYM(_ZN2al23sendMsgPlayerFloorTouchEPNS_9HitSensorES1_);
bool smo_sendMsgPlayerUpperPunch(void* to, void* from) SMO_SYM(_ZN2al23sendMsgPlayerUpperPunchEPNS_9HitSensorES1_);
bool smo_sendMsgPlayerHipDropHipDropSwitch(void* to, void* from) SMO_SYM(_ZN2rs33sendMsgPlayerHipDropHipDropSwitchEPN2al9HitSensorES2_);
bool smo_sendMsgPlayerJumpTakeOffFloor(void* to, void* from) SMO_SYM(_ZN2rs29sendMsgPlayerJumpTakeOffFloorEPN2al9HitSensorES2_);
void* smo_getHitSensor(const void* actor, const char* name) SMO_SYM(_ZN2al12getHitSensorEPKNS_9LiveActorEPKc);
/* al::Triangle (a HitInfo starts with one) */
void* smo_triGetSensor(const void* tri) SMO_SYM(_ZNK2al8Triangle9getSensorEv);
void smo_triCalcForceMovePower(const void* tri, float* out, const float* pos) SMO_SYM(_ZNK2al8Triangle18calcForceMovePowerEPN4sead7Vector3IfEERKS3_);
void smo_triCalcForceRotatePower(const void* tri, float* outQuat) SMO_SYM(_ZNK2al8Triangle20calcForceRotatePowerEPN4sead4QuatIfEE);
const char* smo_getFloorCodeName(const void* tri) SMO_SYM(_ZN2al16getFloorCodeNameERKNS_8TriangleE);
const char* smo_getWallCodeName(const void* tri) SMO_SYM(_ZN2al15getWallCodeNameERKNS_8TriangleE);
const char* smo_getMaterialCodeName(const void* tri) SMO_SYM(_ZN2al19getMaterialCodeNameERKNS_8TriangleE);
void* smo_tryGetStrikeArrowCollisionSensor(const void* coll, const float* start, const float* dir, const void* partsFilter, const void* triFilter) SMO_SYM(_ZN15alCollisionUtil32tryGetStrikeArrowCollisionSensorEPKN2al13IUseCollisionERKN4sead7Vector3IfEES8_PKNS0_24CollisionPartsFilterBaseEPKNS0_18TriangleFilterBaseE);
bool smo_sendMsgPlayerKick(void* to, void* from) SMO_SYM(_ZN2al17sendMsgPlayerKickEPNS_9HitSensorES1_);
bool smo_trySendMsgPlayerAttackTrample(const void* actor, void* my, void* other)
    SMO_SYM(_ZN2rs29trySendMsgPlayerAttackTrampleEPKN2al9LiveActorEPNS0_9HitSensorES5_);

// carrying, as Odyssey Mario carries rocks (PlayerCarryKeeper and its messages to the held object)
bool smo_carryStart(void* keeper, void* sensor) SMO_SYM(_ZN17PlayerCarryKeeper10startCarryEPN2al9HitSensorE);
void smo_carryRelease(void* keeper) SMO_SYM(_ZN17PlayerCarryKeeper12startReleaseEv);
bool smo_carryIsCarry(const void* keeper) SMO_SYM(_ZNK17PlayerCarryKeeper7isCarryEv);
void smo_noticeCarryStart(void* stateWait) SMO_SYM(_ZN15PlayerStateWait16noticeCarryStartEv);
void smo_calcPlayerHoldMtx(float* mtx34, const void* sensor) SMO_SYM(_ZN2rs17calcPlayerHoldMtxEPN4sead8Matrix34IfEEPKN2al9HitSensorE);
bool smo_isMsgPlayerCarryFront(const void* msg) SMO_SYM(_ZN2al21isMsgPlayerCarryFrontEPKNS_9SensorMsgE);
bool smo_isMsgPlayerCarryKeepDemo(const void* msg) SMO_SYM(_ZN2al24isMsgPlayerCarryKeepDemoEPKNS_9SensorMsgE);
bool smo_isMsgPlayerCarryWarp(const void* msg) SMO_SYM(_ZN2al20isMsgPlayerCarryWarpEPKNS_9SensorMsgE);
bool smo_isMsgPlayerCarryShineGetStart(const void* msg) SMO_SYM(_ZN2rs29isMsgPlayerCarryShineGetStartEPKN2al9SensorMsgE);
bool smo_isMsgPlayerCarryShineGetEnd(const void* msg) SMO_SYM(_ZN2rs27isMsgPlayerCarryShineGetEndEPKN2al9SensorMsgE);
bool smo_isMsgPlayerCarryCameraStart(const void* msg) SMO_SYM(_ZN2rs37isMsgPlayerCarryCameraSubjectiveStartEPKN2al9SensorMsgE);
bool smo_isMsgPlayerCarryCameraEnd(const void* msg) SMO_SYM(_ZN2rs35isMsgPlayerCarryCameraSubjectiveEndEPKN2al9SensorMsgE);
bool smo_isMsgPlayerDisregard(const void* msg) SMO_SYM(_ZN2al20isMsgPlayerDisregardEPKNS_9SensorMsgE);
bool smo_isMsgHoldReleaseAll(const void* msg) SMO_SYM(_ZN2al19isMsgHoldReleaseAllEPKNS_9SensorMsgE);
bool smo_isMsgPlayerRelease(const void* msg) SMO_SYM(_ZN2al18isMsgPlayerReleaseEPKNS_9SensorMsgE);
bool smo_isMsgPlayerReleaseBySwing(const void* msg) SMO_SYM(_ZN2al25isMsgPlayerReleaseBySwingEPKNS_9SensorMsgE);
bool smo_tryGetRequestPlayerSpinJumpInfo(float* power, const void* msg) SMO_SYM(_ZN2rs31tryGetRequestPlayerSpinJumpInfoEPfPKN2al9SensorMsgE);
const float* smo_getVelocity(const void* actor) SMO_SYM(_ZN2al11getVelocityEPKNS_9LiveActorE);
bool smo_is2D(const void* dimension) SMO_SYM(_ZN2rs4is2DEPK13IUseDimension);
bool smo_isNerve(const void* user, const void* nerve) SMO_SYM(_ZN2al7isNerveEPKNS_9IUseNerveEPKNS_5NerveE);
void smo_copyPose(void* actor, const void* from) SMO_SYM(_ZN2al8copyPoseEPNS_9LiveActorEPKS0_);
bool smo_isCollidedGround(const void* playerCollision) SMO_SYM(_ZN2rs16isCollidedGroundEPK19IUsePlayerCollision);
// PlayerAnimator (names as sead::SafeString: a vtable and a char*)
struct SmoSafeString { const void* vtable; const char* str; };
void smo_animatorStart(void* animator, const SmoSafeString* name) SMO_SYM(_ZN14PlayerAnimator9startAnimERKN4sead14SafeStringBaseIcEE);
bool smo_animatorIsAnim(const void* animator, const SmoSafeString* name) SMO_SYM(_ZNK14PlayerAnimator6isAnimERKN4sead14SafeStringBaseIcEE);

// SDK: files on the SD card
struct SmoFileHandle { void* handle; };
uint32_t nn_MountSdCardForDebug(const char* name) SMO_SYM(_ZN2nn2fs19MountSdCardForDebugEPKc);
uint32_t nn_OpenFile(SmoFileHandle* out, const char* path, int mode) SMO_SYM(_ZN2nn2fs8OpenFileEPNS0_10FileHandleEPKci);
uint32_t nn_GetFileSize(int64_t* out, SmoFileHandle f) SMO_SYM(_ZN2nn2fs11GetFileSizeEPlNS0_10FileHandleE);
uint32_t nn_ReadFile(SmoFileHandle f, int64_t offset, void* buf, size_t size) SMO_SYM(_ZN2nn2fs8ReadFileENS0_10FileHandleElPvm);
void nn_CloseFile(SmoFileHandle f) SMO_SYM(_ZN2nn2fs9CloseFileENS0_10FileHandleE);

// SDK: threads and mutexes (ThreadType and MutexType are opaque: callers give generous, aligned storage)
uint32_t nn_CreateThread(void* thread, void (*fn)(void*), void* arg, void* stack, size_t stackSize, int priority)
    SMO_SYM(_ZN2nn2os12CreateThreadEPNS0_10ThreadTypeEPFvPvES3_S3_mi);
void nn_StartThread(void* thread) SMO_SYM(_ZN2nn2os11StartThreadEPNS0_10ThreadTypeE);
void nn_SetThreadName(void* thread, const char* name) SMO_SYM(_ZN2nn2os13SetThreadNameEPNS0_10ThreadTypeEPKc);
void nn_SleepThread(int64_t nanoseconds) SMO_SYM(_ZN2nn2os11SleepThreadENS_8TimeSpanE);
void nn_InitializeMutex(void* mutex, bool recursive, int lockLevel) SMO_SYM(_ZN2nn2os15InitializeMutexEPNS0_9MutexTypeEbi);
void nn_LockMutex(void* mutex) SMO_SYM(_ZN2nn2os9LockMutexEPNS0_9MutexTypeE);
void nn_UnlockMutex(void* mutex) SMO_SYM(_ZN2nn2os11UnlockMutexEPNS0_9MutexTypeE);

// SDK: audio out. Layouts from the SDK's own (inlined) InitializeAudioOutParameter / SetAudioOutBufferInfo
struct SmoAudioOutParameter { uint32_t sampleRate; uint16_t channelCount; uint16_t magic; };   // magic 0xcafe
struct SmoAudioOutBuffer { void* next; void* buffer; uint64_t bufferSize; uint64_t dataSize; uint64_t pad[4]; };
uint32_t nn_OpenDefaultAudioOut(void* out, const SmoAudioOutParameter* param)
    SMO_SYM(_ZN2nn5audio19OpenDefaultAudioOutEPNS0_8AudioOutERKNS0_17AudioOutParameterE);
uint32_t nn_StartAudioOut(void* out) SMO_SYM(_ZN2nn5audio13StartAudioOutEPNS0_8AudioOutE);
bool nn_AppendAudioOutBuffer(void* out, SmoAudioOutBuffer* buf) SMO_SYM(_ZN2nn5audio20AppendAudioOutBufferEPNS0_8AudioOutEPNS0_14AudioOutBufferE);
SmoAudioOutBuffer* nn_GetReleasedAudioOutBuffer(void* out) SMO_SYM(_ZN2nn5audio25GetReleasedAudioOutBufferEPNS0_8AudioOutE);
int nn_GetAudioOutSampleRate(const void* out) SMO_SYM(_ZN2nn5audio21GetAudioOutSampleRateEPKNS0_8AudioOutE);
}

void sm64_log(const char* fmt, ...) __attribute__((format(printf, 1, 2)));
void sm64_lock();
void sm64_unlock();
bool sm64_audio_start(const uint8_t* rom);
