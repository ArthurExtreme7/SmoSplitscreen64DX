// Super Mario Odyssey 1.0.0 functions and object layouts the mod uses. Functions are declared by their mangled names,
// which main exports; every name is also listed in syms/twoplayer/game.sym so sail can resolve it.
#pragma once

#include <hk/types.h>

#define SMO(name) asm(#name)

extern "C" {
// player creation
void* smoCreatePlayer(const char* name) SMO(_Z20createPlayerFunctionI19PlayerActorHakoniwaEP15PlayerActorBasePKc);
void* smoCreateBubble(const char* name) SMO(_ZN2al19createActorFunctionI6BubbleEEPNS_9LiveActorEPKc);
void* smoCreateKoopa(const char* name) SMO(_ZN2al19createActorFunctionI5KoopaEEPNS_9LiveActorEPKc);
void smoBubbleInit(void* bubble, const void* info) SMO(_ZN6Bubble4initERKN2al13ActorInitInfoE);
void smoKoopaInit(void* koopa, const void* info) SMO(_ZN5Koopa4initERKN2al13ActorInitInfoE);
void smoKoopaAppear(void* koopa) SMO(_ZN5Koopa6appearEv);
bool smoCheckStrikeArrow(const void* collisionUser, const float* start, const float* dir, const void* partsFilter, const void* triFilter)
    SMO(_ZN15alCollisionUtil16checkStrikeArrowEPKN2al13IUseCollisionERKN4sead7Vector3IfEES8_PKNS0_24CollisionPartsFilterBaseEPKNS0_18TriangleFilterBaseE);
bool smoGetHitPosOnArrow(const void* collisionUser, float* pos, const float* start, const float* dir, const void* partsFilter, const void* triFilter)
    SMO(_ZN15alCollisionUtil16getHitPosOnArrowEPKN2al13IUseCollisionEPN4sead7Vector3IfEERKS6_S9_PKNS0_24CollisionPartsFilterBaseEPKNS0_18TriangleFilterBaseE);
bool smoFindFireSurface(float* pos, float* normal, const void* actor, const float* from, const float* dir, float length)
    SMO(_ZN2al19calcFindFireSurfaceEPN4sead7Vector3IfEES3_PKNS_9LiveActorERKS2_S8_f);
bool smoIsOnFloorCode(const void* actor, const char* code) SMO(_ZN2al25isCollidedGroundFloorCodeEPKNS_9LiveActorEPKc);
void smoSetColliderOffsetY(void* actor, float y) SMO(_ZN2al18setColliderOffsetYEPNS_9LiveActorEf);
int smoGetSubActorNum(const void* actor) SMO(_ZN2al14getSubActorNumEPKNS_9LiveActorE);
void* smoGetSubActor(const void* actor, int index) SMO(_ZN2al11getSubActorEPKNS_9LiveActorEi);
bool smoIsHideModel(const void* actor) SMO(_ZN2al11isHideModelEPKNS_9LiveActorE);
bool smoTryGetStringArg(const char** out, const void* info, const char* key) SMO(_ZN2al15tryGetStringArgEPPKcRKNS_13ActorInitInfoES1_);
void* smoCreateDemoPlayer(const char* name) SMO(_ZN2al19createActorFunctionI10DemoPlayerEEPNS_9LiveActorEPKc);
void smoInitCreateActor(void* actor, const void* info) SMO(_ZN2al32initCreateActorWithPlacementInfoEPNS_9LiveActorERKNS_13ActorInitInfoE);
void smoResetPosition(void* actor) SMO(_ZN2al13resetPositionEPNS_9LiveActorE);
void smoSetQuat(void* actor, const float* quat) SMO(_ZN2al7setQuatEPNS_9LiveActorERKN4sead4QuatIfEE);
void smoKoopaMakeDead(void* koopa) SMO(_ZN5Koopa13makeActorDeadEv);
void smoRequestForceHack(void* hackKeeper, void* sensor, const void* capTargetInfo, void* actor) SMO(_ZN16PlayerHackKeeper26requestForceHackStageStartEPN2al9HitSensorEPK13CapTargetInfoPNS0_9LiveActorE);
bool smoExecuteForceHack(void* hackKeeper, void* bodySensor, void* playerHack) SMO(_ZN16PlayerHackKeeper26executeForceHackStageStartEPN2al9HitSensorEP14IUsePlayerHack);
void smoPrepareStageStartHack(void* stateHack) SMO(_ZN15PlayerStateHack21prepareStageStartHackEv);
void smoSyncHost(void* modelChanger, bool isShow) SMO(_ZN26PlayerModelChangerHakoniwa8syncHostEb);
void* smoCreatePadRumbleKeeper(const void* actor, int port) SMO(_ZN2al21createPadRumbleKeeperEPKNS_9LiveActorEi);
void* smoGetSceneObj(const void* holder, int id) SMO(_ZN2al11getSceneObjEPKNS_18IUseSceneObjHolderEi);
void smoSetSceneObj(const void* holder, void* obj, int id) SMO(_ZN2al11setSceneObjEPKNS_18IUseSceneObjHolderEPNS_9ISceneObjEi);

// the stage's heap
void* smoGetCurrentHeap() SMO(_ZN2al14getCurrentHeapEv);

// pose, models, sensors
const float* smoGetTrans(const void* actor) SMO(_ZN2al8getTransEPKNS_9LiveActorE);
const float* smoGetQuat(const void* actor) SMO(_ZN2al7getQuatEPKNS_9LiveActorE);
void smoSetVelocityZero(void* actor) SMO(_ZN2al15setVelocityZeroEPNS_9LiveActorE);
float smoCalcDitherDistance(const void* animator) SMO(_ZNK2al19ActorDitherAnimator17calcJudgeDistanceEv);
float smoDitherNearStart(const void* animator) SMO(_ZNK2al19ActorDitherAnimator24getNearClipStartDistanceEv);
float smoDitherNearEnd(const void* animator) SMO(_ZNK2al19ActorDitherAnimator22getNearClipEndDistanceEv);
void smoSetModelAlphaMask(void* actor, float alpha) SMO(_ZN2al17setModelAlphaMaskEPNS_9LiveActorEf);
void smoShowModel(void* actor) SMO(_ZN2al15showModelIfHideEPNS_9LiveActorE);
void smoHideModel(void* actor) SMO(_ZN2al15hideModelIfShowEPNS_9LiveActorE);
void smoSensorsOn(void* keeper) SMO(_ZN2al15HitSensorKeeper16validateBySystemEv);
void smoSensorsOff(void* keeper) SMO(_ZN2al15HitSensorKeeper18invalidateBySystemEv);

// player state
bool smoIsNerve(const void* nerveUser, const void* nerve) SMO(_ZN2al7isNerveEPKNS_9IUseNerveEPKNS_5NerveE);
void smoSetNerve(void* nerveUser, const void* nerve) SMO(_ZN2al8setNerveEPNS_9IUseNerveEPKNS_5NerveE);
bool smoIsPlayerOnGround(const void* actor) SMO(_ZN2rs22isPlayerCollidedGroundEPKN2al9LiveActorE);
bool smoIsPlayerDead(const void* actor) SMO(_ZN14PlayerFunction18isPlayerDeadStatusEPKN2al9LiveActorE);
void smoWarpPlayer(const void* actor, const float* trans, const float* quat)
    SMO(_ZN2rs17replaceDemoPlayerEPKN2al9LiveActorERKN4sead7Vector3IfEERKNS4_4QuatIfEE);
void smoCancelBind(void* bindKeeper) SMO(_ZN16PlayerBindKeeper10cancelBindEv);
bool smoCancelHack(void* hackKeeper) SMO(_ZN16PlayerHackKeeper10cancelHackEv);
void smoKillHack(void* hackKeeper) SMO(_ZN16PlayerHackKeeper13forceKillHackEv);
// enemies made in the middle of a stage (spawn.cpp)
void* smoCreatePlacementActor(const void* info, const void* placementInfo) SMO(_ZN2al31createPlacementActorFromFactoryERKNS_13ActorInitInfoEPKNS_13PlacementInfoE);
void smoProjectActorFactoryCtor(void* factory) SMO(_ZN19ProjectActorFactoryC1Ev);
void smoWaitUpdateCalcView(const void* kit) SMO(_ZN2al18waitUpdateCalcViewEPKNS_12LiveActorKitE);
void smoShadowAfterPlacement(void* shadowKeeper, void* graphics) SMO(_ZN2al12ShadowKeeper18initAfterPlacementEPNS_18GraphicsSystemInfoE);
void smoCreateExecutorTable(void* executor) SMO(_ZN2al24ExecutorActorExecuteBase19createExecutorTableEv);
void smoCollisionPartsOn(void* parts) SMO(_ZN2al14CollisionParts16validateBySystemEv);
void smoCollisionPartsOff(void* parts) SMO(_ZN2al14CollisionParts18invalidateBySystemEv);
void* smoHeapMgrSetCurrent(void* mgr, void* heap) SMO(_ZN4sead7HeapMgr15setCurrentHeap_EPNS_4HeapE);
void* smoGetWorldResourceHeap() SMO(_ZN2al20getWorldResourceHeapEv);
void* smoGetSceneResourceHeap() SMO(_ZN2al20getSceneResourceHeapEv);
const void* smoGetCurrentNerve(const void* keeper) SMO(_ZNK2al11NerveKeeper15getCurrentNerveEv);
void smoResetNpcBalloon(void* info) SMO(_ZN19NpcEventBalloonInfo5resetEv);
bool smoIsMsgInitHack(const void* msg) SMO(_ZN2rs13isMsgInitHackEPKN2al9SensorMsgE);
bool smoIsEndLoadWorldResource(const void* loader) SMO(_ZNK19WorldResourceLoader22isEndLoadWorldResourceEv);
bool smoSendCapStartLockOn(void* target, void* capSensor) SMO(_ZN2rs21sendMsgCapStartLockOnEPN2al9HitSensorES2_);
void smoCapPrepareLockOn(void* hackCap, void* target) SMO(_ZN7HackCap13prepareLockOnEPN2al9HitSensorE);
s32 smoGetSensorNum(const void* keeper) SMO(_ZNK2al15HitSensorKeeper12getSensorNumEv);
void* smoGetSensor(const void* keeper, int index) SMO(_ZNK2al15HitSensorKeeper9getSensorEi);
bool smoIsActorDead(const void* actor) SMO(_ZN2al6isDeadEPKNS_9LiveActorE);
void smoSetCollisionTrigger(void* trigger, int which) SMO(_ZN13PlayerTrigger3setENS_17ECollisionTriggerE);
constexpr int cTriggerFallFromStart = 7;
void smoResetJudge(void* judge) SMO(_ZN2rs10resetJudgeEP6IJudge);
bool smoIsPlayerInWater(const void* actor) SMO(_ZN2rs15isPlayerInWaterEPKN2al9LiveActorE);
bool smoIsSeparatePlay(const void* sceneObjHolder) SMO(_ZN2rs14isSeparatePlayEPKN2al18IUseSceneObjHolderE);
void smoEndHackStartDemo(void* hackKeeper, void* hackActor) SMO(_ZN16PlayerHackKeeper16endHackStartDemoEPN2al9LiveActorE);
void smoCapRequestReturn(void* hackCap, bool* refused) SMO(_ZN7HackCap13requestReturnEPb);
bool smoSendCapCancelLockOn(void* target, void* capSensor) SMO(_ZN2rs22sendMsgCapCancelLockOnEPN2al9HitSensorES2_);
void smoReleaseCarry(void* carryKeeper) SMO(_ZN17PlayerCarryKeeper21startCancelAndReleaseEv);
bool smoIsCarry(const void* carryKeeper) SMO(_ZNK17PlayerCarryKeeper7isCarryEv);
bool smoIsCapHide(const void* hackCap) SMO(_ZNK7HackCap6isHideEv);
void smoForcePutOn(void* hackCap) SMO(_ZN7HackCap10forcePutOnEv);
bool smoIsInDeathArea(const void* actor) SMO(_ZN2al13isInDeathAreaEPKNS_9LiveActorE);
bool smoIsInForceRecovery(const void* areaChecker, float* trans, float* normal, const void** area, const float* at)
    SMO(_ZNK17PlayerAreaChecker17isInForceRecoveryEPN4sead7Vector3IfEES3_PPKN2al7AreaObjERKS2_);
bool smoIsActiveDemo(const void* actor) SMO(_ZN2rs12isActiveDemoEPKN2al9LiveActorE);

// camera: the engine has two views (P2's is index 1), and each "Sub"/"View" function has a view of its own
void smoSetLayoutScale(void* useLayout, float scale) SMO(_ZN2al13setLocalScaleEPNS_10IUseLayoutEf);
bool smoIsHackRadicon(const void* player) SMO(_ZN2rs22isPlayerHackRadiconNpcEPKN2al9LiveActorE);
bool smoIsTalkShine(const void* ctrl) SMO(_ZNK25EventFlowSceneExecuteCtrl28isExistRequestGetShineDirectEv);
bool smoIsTalkAchievement(const void* ctrl) SMO(_ZNK25EventFlowSceneExecuteCtrl28isExistRequestGetAchievementEv);
bool smoIsTalkBgmList(const void* ctrl) SMO(_ZNK25EventFlowSceneExecuteCtrl25isExistRequestOpenBgmListEv);
bool smoIsTalkShineList(const void* ctrl) SMO(_ZNK25EventFlowSceneExecuteCtrl27isExistRequestOpenShineListEv);
bool smoIsRankingWanted(const void* npc) SMO(_ZNK10RankingNpc19isRequestOpenLayoutEv);
bool smoIsRocketWorldMap(const void* rocket) SMO(_ZNK16ShineTowerRocket10isWorldMapEv);
bool smoIsHtmlWanted(const void* sceneObjHolder) SMO(_ZN2rs28isExistRequestShowHtmlViewerEPKN2al18IUseSceneObjHolderE);
bool smoIsActiveDemoHackFirst(const void* scene) SMO(_ZN2rs26isActiveDemoHackStartFirstEPKN2al5SceneE);
float smoGetMainAspect(const void* scene) SMO(_ZN2al29getSceneFrameBufferMainAspectEPKNS_5SceneE);
void smoSetCameraAspect(void* scene, float view0, float view1) SMO(_ZN2al15setCameraAspectEPNS_5SceneEff);
const void* smoGetViewMtxPtr(const void* sceneCameraInfo, int view) SMO(_ZN2al13getViewMtxPtrEPKNS_15SceneCameraInfoEi);
const void* smoGetLookAtCamera(const void* cameraUser, int view) SMO(_ZN2al15getLookAtCameraEPKNS_10IUseCameraEi);
const void* smoGetProjection(const void* cameraUser, int view) SMO(_ZN2al13getProjectionEPKNS_10IUseCameraEi);
const void* smoGetProjectionMtxPtr(const void* sceneCameraInfo, int view) SMO(_ZN2al19getProjectionMtxPtrEPKNS_15SceneCameraInfoEi);
void smoStartCameraSub(const void* cameraUser, void* ticket, int step) SMO(_ZN2al14startCameraSubEPKNS_10IUseCameraEPNS_12CameraTicketEi);
void smoEndCamera(const void* cameraUser, void* ticket, int step, bool flag) SMO(_ZN2al9endCameraEPKNS_10IUseCameraEPNS_12CameraTicketEib);
void smoEndCameraSub(const void* cameraUser, void* ticket, int step) SMO(_ZN2al12endCameraSubEPKNS_10IUseCameraEPNS_12CameraTicketEi);
void smoSetViewCameraTarget(void* cameraUser, void* target, int view) SMO(_ZN2al19setViewCameraTargetEPNS_10IUseCameraEPNS_16CameraTargetBaseEi);
void smoSetViewCameraInput(void* cameraUser, const void* input, int view) SMO(_ZN2al18setViewCameraInputEPNS_10IUseCameraEPKNS_12ICameraInputEi);
void smoPlayerCameraTargetCtor(void* target, const void* player) SMO(_ZN18PlayerCameraTargetC1EPKN2al9LiveActorE);
int smoGetPadPoseDeviceNum(int port) SMO(_ZN2al19getPadPoseDeviceNumEi);
bool smoGetPadPose(float* side, float* up, float* front, int port, int device) SMO(_ZN2al10getPadPoseEPN4sead7Vector3IfEES3_S3_ii);
void smoHeadArrowCtor(void* arrow, const char* name) SMO(_ZN19RouteGuideHeadArrowC1EPKc);
void smoHeadArrowUpdate(void* arrow, const float* from, const float* goal, bool isHorizontal, bool isOn) SMO(_ZN19RouteGuideHeadArrow6updateERKN4sead7Vector3IfEES4_bb);
void smoHeadArrowForceEnd(void* arrow) SMO(_ZN19RouteGuideHeadArrow8forceEndEv);
void smoInitActorNoPlacement(void* actor, const void* info) SMO(_ZN2al30initCreateActorNoPlacementInfoEPNS_9LiveActorERKNS_13ActorInitInfoE);
void smoProjectCameraInputCtor(void* input, const void* player) SMO(_ZN18ProjectCameraInputC1EPKN2al9LiveActorE);
void smoAreaCameraSwitcherCtor(void* switcher, void* director, void* areaDirector, int view)
    SMO(_ZN2al18AreaCameraSwitcherC1EPNS_14CameraDirectorEPNS_15AreaObjDirectorEi);
void smoCameraStopJudgeCtor(void* judge) SMO(_ZN2al15CameraStopJudgeC1Ev);
void smoCameraStopJudgeUpdate(void* judge, const float* pos) SMO(_ZN2al15CameraStopJudge6updateERKN4sead7Vector3IfEE);
void smoCameraCollideInfoCtor(void* info) SMO(_ZN2al29CameraTargetCollideInfoHolderC1Ev);
void smoCameraCollideInfoUpdate(void* info, bool isOnGround, const float* pos, const float* velocity, const float* gravity)
    SMO(_ZN2al29CameraTargetCollideInfoHolder6updateEbRKN4sead7Vector3IfEES5_S5_);

void smoCameraRequestsCtor(void* requests) SMO(_ZN2al24CameraRequestParamHolderC1Ev);
const void* smoGetSceneCameraInfo(const void* cameraUser) SMO(_ZN2al18getSceneCameraInfoEPKNS_10IUseCameraE);
void smoSetLayoutTrans(void* useLayout, const float* pos2) SMO(_ZN2al13setLocalTransEPNS_10IUseLayoutERKN4sead7Vector2IfEE);
struct Size2 { float width, height; };
Size2 smoGetTextSize(const void* useLayout, const char* pane) SMO(_ZN2al22getTextBoxDrawRectSizeEPKNS_10IUseLayoutEPKc);
bool smoIsBalloonVoice(const void* balloonMessage) SMO(_ZNK2al14BalloonMessage20isVoicePlayerPlayingEv);
void smoUpdateNpcBalloon(void* director) SMO(_ZN16NpcEventDirector13updateBalloonEv);
void smoKillNpcBalloon(void* director) SMO(_ZN16NpcEventDirector29killAllBalloonForSnapShotModeEv);
void smoBalloonNodeWait(void* node) SMO(_ZN27EventFlowNodeMessageBalloon7exeWaitEv);
void smoBalloonNodeScare(void* node) SMO(_ZN27EventFlowNodeMessageBalloon8exeScareEv);
bool smoIsScare(const void* useEventFlow) SMO(_ZN2al7isScareEPKNS_17IUseEventFlowDataE);
bool smoIsPlayer2D(const void* actor) SMO(_ZN2rs10isPlayer2DEPKN2al9LiveActorE);
bool smoCalcHeadPos(float* out, const void* actor) SMO(_ZN2rs30tryCalcPlayerModelHeadJointPosEPN4sead7Vector3IfEEPKN2al9LiveActorE);
const float* smoGetHeadPos(const void* actor) SMO(_ZN2rs16getPlayerHeadPosEPKN2al9LiveActorE);
void smoCalcPlayerFront(float* out, const void* actor) SMO(_ZN2rs18calcPlayerFrontDirEPN4sead7Vector3IfEEPKN2al9LiveActorE);
void smoSetPaneAlpha(void* useLayout, const char* pane, float alpha) SMO(_ZN2al17setPaneLocalAlphaEPNS_10IUseLayoutEPKcf);
void smoLayoutPos(float* out, const void* sceneCameraInfo, const float* world, int view)   // x, y, distance on a 1280x720 screen
    SMO(_ZN2al25calcLayoutPosFromWorldPosEPN4sead7Vector3IfEEPKNS_15SceneCameraInfoERKS2_i);

// drawing
void smoRenderBufferCtor(void* buffer) SMO(_ZN3agl12RenderBufferC1Ev);
void smoRenderBufferDtor(void* buffer) SMO(_ZN3agl12RenderBufferD1Ev);
void smoAttacherCtor(void* attacher, void* drawContext, void* buffer, const void* color, const void*, const void*, const void*, const void* depth)
    SMO(_ZN2al20RenderBufferAttacherC1EPN3agl11DrawContextEPNS1_12RenderBufferEPKNS1_11TextureDataES8_S8_S8_PKNS1_17RenderTargetDepthE);
void smoAttacherDtor(void* attacher) SMO(_ZN2al20RenderBufferAttacherD1Ev);
void smoInvalidateTarget(const void* target, void* drawContext) SMO(_ZNK3agl17RenderTargetColor18invalidateGPUCacheEPNS_11DrawContextE);
void* smoAllocTexture(void* allocator, void* drawContext, const void* name, int format, u32 width, u32 height, u32 mips, void* memory,
    int type, bool, bool)
    SMO(_ZN3agl3utl23DynamicTextureAllocator5allocEPNS_11DrawContextERKN4sead14SafeStringBaseIcEENS_13TextureFormatEjjjPNS_14GPUMemVoidAddrENS1_12AllocateTypeEbb);
void smoFreeTexture(void* allocator, const void* texture) SMO(_ZN3agl3utl23DynamicTextureAllocator4freeEPKNS_11TextureDataE);
void smoDrawSystem(const void* renderer, const void* renderInfo) SMO(_ZNK2al12ViewRenderer10drawSystemERKNS_18GraphicsRenderInfoE);
void smoDoPartsCompute(const void* graphics, const void* computeInfo) SMO(_ZNK2al18GraphicsSystemInfo22doPartsGraphicsComputeERKNS_19GraphicsComputeInfoE);
void smoUpdateComputeParams(void* holder) SMO(_ZN2al18EffectShaderHolder27updateShaderParamForComputeEv);
void smoDrawShadowMask(const void* director, void* drawContext, const void* depth) SMO(_ZNK2al22DepthShadowMapDirector10drawToMaskEPN3agl11DrawContextEPKNS1_17RenderTargetDepthE);
void smoUpdateActorShadow(void* director, void* shadow, const void* camera, const void* projection) SMO(_ZN2al22DepthShadowMapDirector13updateViewGpuEPNS0_10ShadowInfoEPKN4sead6CameraEPKNS_10ProjectionE);
void smoDrawSunShadow(const void* drawer, void* drawContext) SMO(_ZNK2al17DepthShadowDrawer25allocAndDrawToDepthShadowEPN3agl11DrawContextE);
void smoFreeSunShadow(const void* drawer) SMO(_ZNK2al17DepthShadowDrawer18cleanupDepthShadowEv);
// what neither view can see: tests of the GPU (agl::cull::OcclusionQuery), parts of big models
bool smoGetZPassCountAt(const void* query, u64* count, int slot) SMO(_ZNK3agl4cull14OcclusionQuery13getZPassCountEPmi);
bool smoIsInsideOcclusion(const void* modelQuery, const float* pos) SMO(_ZNK2al19ModelOcclusionQuery8isInsideERKN4sead7Vector3IfEE);
void smoCalcViewVolume(void* volume, const void* viewMtx, const void* projMtx) SMO(_ZN2al14calcViewVolumeEPN2nn3g3d10ViewVolumeERKN4sead8Matrix34IfEERKNS4_8Matrix44IfEE);
int smoMakeSubMeshRange(const void* shape, void* ranges, const void* volume, int lod) SMO(_ZNK2nn3g3d8ShapeObj16MakeSubMeshRangeEPNS0_12SubMeshRangeERKNS0_10ViewVolumeEi);
void smoTryChangeShaderMode(void* drawContext, int mode) SMO(_ZN2al19tryChangeShaderModeEPN3agl11DrawContextENS0_10ShaderModeE);
void smoGetJointTrans(const void* jointMtx, float* out) SMO(_ZNK2al11JointMtxPtr14getTranslationEPN4sead7Vector3IfEE);
const float* smoGetViewCameraPos(const void* sceneCameraInfo, int view) SMO(_ZN2al12getCameraPosEPKNS_15SceneCameraInfoEi);
void smoFreeShadowMask(const void* director) SMO(_ZNK2al22DepthShadowMapDirector22freeDepthShadowMapMaskEv);

// save data, controllers
void smoMakeGameDataAccessor(void** out, const void* sceneObjHolder)
    SMO(_ZN22GameDataHolderAccessorC1EPKN2al18IUseSceneObjHolderE);
void* smoGetHitPointData(const void* gameDataFile) SMO(_ZNK12GameDataFile21getPlayerHitPointDataEv);
int smoGetPlayerPort(int player) SMO(_ZN2al23getPlayerControllerPortEi);
bool smoIsPadConnected(int port) SMO(_ZN2al14isPadConnectedEi);
bool smoIsPadTriggerA(int port) SMO(_ZN2al13isPadTriggerAEi);
bool smoIsPadTypeJoySingle(int port) SMO(_ZN2al18isPadTypeJoySingleEi);
bool smoIsPadTriggerB(int port) SMO(_ZN2al13isPadTriggerBEi);
bool smoIsPadTriggerX(int port) SMO(_ZN2al13isPadTriggerXEi);
bool smoIsPadTriggerY(int port) SMO(_ZN2al13isPadTriggerYEi);
bool smoIsPadTriggerL(int port) SMO(_ZN2al13isPadTriggerLEi);
bool smoIsPadTriggerR(int port) SMO(_ZN2al13isPadTriggerREi);
bool smoIsPadHoldL(int port) SMO(_ZN2al10isPadHoldLEi);
bool smoIsPadHoldR(int port) SMO(_ZN2al10isPadHoldREi);
bool smoIsPadReleaseL(int port) SMO(_ZN2al13isPadReleaseLEi);
bool smoIsPadReleaseR(int port) SMO(_ZN2al13isPadReleaseREi);
bool smoIsPadTriggerUp(int port) SMO(_ZN2al14isPadTriggerUpEi);
bool smoIsPadRepeatUp(int port) SMO(_ZN2al13isPadRepeatUpEi);
bool smoIsPadRepeatDown(int port) SMO(_ZN2al15isPadRepeatDownEi);
bool smoIsPadRepeatLeft(int port) SMO(_ZN2al15isPadRepeatLeftEi);
bool smoIsPadRepeatRight(int port) SMO(_ZN2al16isPadRepeatRightEi);

// loading zones
bool smoIsInChangeStageArea(const void* actor, const float* pos) SMO(_ZN2rs19isInChangeStageAreaEPKN2al9LiveActorEPKN4sead7Vector3IfEE);

// the life gauge (CounterLifeCtrl)
void smoLifeCtrlCtor(void* ctrl, const void* layoutInitInfo, const void* playerHolder, const void* subCameraRenderer)
    SMO(_ZN15CounterLifeCtrlC1ERKN2al14LayoutInitInfoEPKNS0_12PlayerHolderEPKNS0_17SubCameraRendererE);
void smoLifeCtrlAppear(void* ctrl) SMO(_ZN15CounterLifeCtrl6appearEv);
void smoLifeCtrlEnd(void* ctrl) SMO(_ZN15CounterLifeCtrl3endEv);
void smoLifeCtrlKill(void* ctrl) SMO(_ZN15CounterLifeCtrl4killEv);
void smoUpdateNerve(void* nerveExecutor) SMO(_ZN2al13NerveExecutor11updateNerveEv);

// carrying, as Mario carries rocks: PlayerCarryKeeper and its messages to what is held
bool smoStartCarry(void* keeper, void* sensor) SMO(_ZN17PlayerCarryKeeper10startCarryEPN2al9HitSensorE);
void smoNoticeCarryStart(void* stateWait) SMO(_ZN15PlayerStateWait16noticeCarryStartEv);
void smoCalcPlayerHoldMtx(float* mtx34, const void* sensor) SMO(_ZN2rs17calcPlayerHoldMtxEPN4sead8Matrix34IfEEPKN2al9HitSensorE);
bool smoIsMsgCarryFront(const void* msg) SMO(_ZN2al21isMsgPlayerCarryFrontEPKNS_9SensorMsgE);
bool smoIsMsgCarryKeepDemo(const void* msg) SMO(_ZN2al24isMsgPlayerCarryKeepDemoEPKNS_9SensorMsgE);
bool smoIsMsgCarryWarp(const void* msg) SMO(_ZN2al20isMsgPlayerCarryWarpEPKNS_9SensorMsgE);
bool smoIsMsgCarryShineGetStart(const void* msg) SMO(_ZN2rs29isMsgPlayerCarryShineGetStartEPKN2al9SensorMsgE);
bool smoIsMsgCarryShineGetEnd(const void* msg) SMO(_ZN2rs27isMsgPlayerCarryShineGetEndEPKN2al9SensorMsgE);
bool smoIsMsgCarryCameraStart(const void* msg) SMO(_ZN2rs37isMsgPlayerCarryCameraSubjectiveStartEPKN2al9SensorMsgE);
bool smoIsMsgCarryCameraEnd(const void* msg) SMO(_ZN2rs35isMsgPlayerCarryCameraSubjectiveEndEPKN2al9SensorMsgE);
bool smoIsMsgHoldReleaseAll(const void* msg) SMO(_ZN2al19isMsgHoldReleaseAllEPKNS_9SensorMsgE);
bool smoIsMsgRelease(const void* msg) SMO(_ZN2al18isMsgPlayerReleaseEPKNS_9SensorMsgE);
bool smoIsMsgReleaseBySwing(const void* msg) SMO(_ZN2al25isMsgPlayerReleaseBySwingEPKNS_9SensorMsgE);
void* smoGetHitSensor(const void* actor, const char* name) SMO(_ZN2al12getHitSensorEPKNS_9LiveActorEPKc);
bool smoIs2D(const void* dimension) SMO(_ZN2rs4is2DEPK13IUseDimension);
void smoAllow2D(void* dimensionKeeper) SMO(_ZN20ActorDimensionKeeper8validateEv);  // as a pipe does; off again once he is 3D
const float* smoGetGravity(const void* actor) SMO(_ZN2al10getGravityEPKNS_9LiveActorE);
void smoSetGravity(const void* actor, const float* gravity) SMO(_ZN2al10setGravityEPKNS_9LiveActorERKN4sead7Vector3IfEE);
bool smoIsCollidedGround(const void* collision) SMO(_ZN2rs16isCollidedGroundEPK19IUsePlayerCollision);
void smoSetTrans(void* actor, const float* trans) SMO(_ZN2al8setTransEPNS_9LiveActorERKN4sead7Vector3IfEE);
void smoUpdatePoseQuat(void* actor, const float* quat) SMO(_ZN2al14updatePoseQuatEPNS_9LiveActorERKN4sead4QuatIfEE);    // setQuat leaves the matrix he is drawn with as it was
void smoSetVelocity(void* actor, const float* velocity) SMO(_ZN2al11setVelocityEPNS_9LiveActorERKN4sead7Vector3IfEE);
void smoCalcFrontDir(float* out, const void* actor) SMO(_ZN2al12calcFrontDirEPN4sead7Vector3IfEEPKNS_9LiveActorE);
void smoUpdatePoseMtx(void* actor, const float* mtx34) SMO(_ZN2al13updatePoseMtxEPNS_9LiveActorEPKN4sead8Matrix34IfEE);
void smoReceiveForce(void* pushReceiver, const float* force) SMO(_ZN18PlayerPushReceiver18receiveForceDirectERKN4sead7Vector3IfEE);
void smoCopyPose(void* actor, const void* from) SMO(_ZN2al8copyPoseEPNS_9LiveActorEPKS0_);
// names are sead::SafeString: a vtable and a char*
struct SmoSafeString { const void* vtable; const char* str; };
struct StickValue { float x, y; };                         // sead::Vector2f, returned in s0 and s1
StickValue smoGetCameraMoveInput(const void* actor, int port, int option, bool isStickPress) SMO(_ZN19PlayerInputFunction18getCameraMoveInputEPKN2al9LiveActorEiib);
bool smoIsExistFile(const SmoSafeString* path) SMO(_ZN2al11isExistFileERKN4sead14SafeStringBaseIcEE);
void* smoLoadFile(const SmoSafeString* path, int alignment) SMO(_ZN2al8loadFileERKN4sead14SafeStringBaseIcEEi);
bool smoIsExistArchive(const SmoSafeString* path) SMO(_ZN2al14isExistArchiveERKN4sead14SafeStringBaseIcEE);
void smoStartAnim(void* animator, const SmoSafeString* name) SMO(_ZN14PlayerAnimator9startAnimERKN4sead14SafeStringBaseIcEE);
bool smoIsAnim(const void* animator, const SmoSafeString* name) SMO(_ZNK14PlayerAnimator6isAnimERKN4sead14SafeStringBaseIcEE);
bool smoIsAnimEnd(const void* animator) SMO(_ZNK14PlayerAnimator9isAnimEndEv);
}

extern "C" {
// the wardrobe
void* smoGetSensorHost(const void* sensor) SMO(_ZN2al13getSensorHostEPKNS_9HitSensorE);
int smoGetRandom(int max) SMO(_ZN2al9getRandomEi);
void smoListInit(void* list, int num) SMO(_ZN20CommonHorizontalList8initDataEi);
void smoListSetImages(void* list, void** textures, const char* pane) SMO(_ZN20CommonHorizontalList12setImageDataEPPN2nn4ui2d11TextureInfoEPKc);
void smoSetCounter(void* layout, int num) SMO(_ZN2rs10setCounterEPN2al11LayoutActorEi);

bool smoIsSensorPlayer(const void* sensor) SMO(_ZN2al14isSensorPlayerEPKNS_9HitSensorE);
bool smoIsPlayerEnableTalkGround(const void* actor) SMO(_ZN2rs24isPlayerEnableTalkGroundEPKN2al9LiveActorE);

// heaps
void* smoGetSceneHeap() SMO(_ZN2al12getSceneHeapEv);
void* smoCreateFrameHeap(size size, const SmoSafeString* name, void* parent, int alignment, int direction, bool isThreadSafe)
    SMO(_ZN4sead9FrameHeap9tryCreateEmRKNS_14SafeStringBaseIcEEPNS_4HeapEiNS5_13HeapDirectionEb);
void smoAddResourceCategory(const SmoSafeString* name, int max, void* heap) SMO(_ZN2al19addResourceCategoryERKN4sead14SafeStringBaseIcEEiPNS0_4HeapE);
void smoRemoveResourceCategory(const SmoSafeString* name) SMO(_ZN2al22removeResourceCategoryERKN4sead14SafeStringBaseIcEE);
void* smoFindResource(const SmoSafeString* path) SMO(_ZN2al12findResourceERKN4sead14SafeStringBaseIcEE);     // only one that is loaded
void* smoGetOtherFile(const void* resource, const SmoSafeString* name) SMO(_ZNK2al8Resource12getOtherFileERKN4sead14SafeStringBaseIcEE);
bool smoIsHaveCloth(void* gameData, const char* name) SMO(_ZN2rs11isHaveClothE22GameDataHolderAccessorPKc);
bool smoIsHaveCap(void* gameData, const char* name) SMO(_ZN2rs9isHaveCapE22GameDataHolderAccessorPKc);
void smoClearFileLoader() SMO(_ZN2al20clearFileLoaderEntryEv);

// starting a stage again
const char* smoGetStageName(const void* gameData) SMO(_ZNK14GameDataHolder19getCurrentStageNameEv);
void smoChangeStageInfoCtor(void* info, const void* gameData, const char* startId, const char* stage, bool isReturn, int scenario, int subScenario)
    SMO(_ZN15ChangeStageInfoC1EPK14GameDataHolderPKcS4_biNS_15SubScenarioTypeE);
void smoChangeNextStage(void* gameData, const void* info, int raceType) SMO(_ZN14GameDataHolder15changeNextStageEPK15ChangeStageInfoi);

// sounds
const float* smoGetEmitterPos(const void* emitter) SMO(_ZNK2al9SeEmitter11getPositionEv);
u32 smoGetWaveFileCount(const void* archive) SMO(_ZNK2nn3atk6detail21WaveArchiveFileReader16GetWaveFileCountEv);
void smoAttachSoundMemory(void* pool, void* memory, size size) SMO(_ZN2nn3atk11SoundSystem16AttachMemoryPoolEPNS_5audio14MemoryPoolTypeEPvm);

// moons (Shine), and what collecting one does in the retail game
bool smoIsFirstStep(const void* nerveUser) SMO(_ZN2al11isFirstStepEPKNS_9IUseNerveE);
bool smoIsGreaterEqualStep(const void* nerveUser, int step) SMO(_ZN2al18isGreaterEqualStepEPKNS_9IUseNerveEi);
void smoStartAction(void* actor, const char* name) SMO(_ZN2al11startActionEPNS_9LiveActorEPKc);
bool smoIsActionEnd(const void* actor) SMO(_ZN2al11isActionEndEPKNS_9LiveActorE);
bool smoIsExistAction(const void* actor, const char* name) SMO(_ZN2al13isExistActionEPKNS_9LiveActorEPKc);
void smoResetQuatPosition(void* actor, const float* quat, const float* trans) SMO(_ZN2al17resetQuatPositionEPNS_9LiveActorERKN4sead4QuatIfEERKNS2_7Vector3IfEE);
bool smoIsPlayerHackTank(const void* actor) SMO(_ZN2rs16isPlayerHackTankEPKN2al9LiveActorE);
void smoStartHitReaction(const void* actor, const char* name) SMO(_ZN2al16startHitReactionEPKNS_9LiveActorEPKc);
void smoStartBgm(const void* audioUser, const char* name, int, int) SMO(_ZN2al8startBgmEPKNS_15IUseAudioKeeperEPKcii);
void smoSetGotShine(void* gameData, const void* shineInfo) SMO(_ZN16GameDataFunction11setGotShineE20GameDataHolderWriterPK9ShineInfo);
void smoSetRequireSave(void* gameData) SMO(_ZN14GameDataHolder14setRequireSaveEv);
void smoInvalidateQuest(const void* questInfo) SMO(_ZN2rs15invalidateQuestEPK9QuestInfo);
void smoRecoverOxygen(const void* actor) SMO(_ZN2rs20recoveryPlayerOxygenEPKN2al9LiveActorE);
void smoRecoverPlayerMax(const void* actor) SMO(_ZN16GameDataFunction17recoveryPlayerMaxEPKN2al9LiveActorE);
void smoShineSwitchGet(void* shine) SMO(_ZN5Shine11onSwitchGetEv);
void smoStartShineCount(void* shineCounter, bool isTen) SMO(_ZN12ShineCounter14startCountAnimEb);
bool smoIsLayoutWait(const void* stageSceneLayout) SMO(_ZNK16StageSceneLayout6isWaitEv);

// objects in a player's hands
bool smoSendRelease(void* target, void* holder) SMO(_ZN2al20sendMsgPlayerReleaseEPNS_9HitSensorES1_);
void smoEndCarry(void* carryKeeper) SMO(_ZN17PlayerCarryKeeper12startReleaseEv);
bool smoIsInCarryBan(const void* areaChecker, const float* at) SMO(_ZNK17PlayerAreaChecker12isInCarryBanERKN4sead7Vector3IfEE);
float smoGetSensorRadius(const void* sensor) SMO(_ZN2al15getSensorRadiusEPKNS_9HitSensorE);
const float* smoGetSensorPos(const void* sensor) SMO(_ZN2al12getSensorPosEPKNS_9HitSensorE);

// the bubble: PlayerRecoverySafetyPoint, one per player
void smoStartRecovery(void* recovery, float up) SMO(_ZN25PlayerRecoverySafetyPoint13startRecoveryEf);
void smoUpdateRecoveryBubble(void* recovery) SMO(_ZN25PlayerRecoverySafetyPoint20updateRecoveryBubbleEv);
void smoStartBubbleWait(void* recovery) SMO(_ZN25PlayerRecoverySafetyPoint15startBubbleWaitEv);
void smoEndRecovery(void* recovery) SMO(_ZN25PlayerRecoverySafetyPoint11endRecoveryEv);
bool smoIsRecoveryValid(const void* recovery) SMO(_ZNK25PlayerRecoverySafetyPoint7isValidEv);
bool smoSendMarioDeathArea(void* hackKeeper) SMO(_ZN16PlayerHackKeeper18sendMarioDeathAreaEv);
const float* smoGetLeftStick(int port) SMO(_ZN2al12getLeftStickEi);
bool smoIsPadHoldA(int port) SMO(_ZN2al10isPadHoldAEi);
bool smoIsPadHoldB(int port) SMO(_ZN2al10isPadHoldBEi);
bool smoIsPadHoldX(int port) SMO(_ZN2al10isPadHoldXEi);
bool smoIsPadHoldY(int port) SMO(_ZN2al10isPadHoldYEi);

// rocket flowers
void smoFlowerWatcherCtor(void* watcher, const void* actorInitInfo) SMO(_ZN24RocketFlowerEquipWatcherC1ERKN2al13ActorInitInfoE);
bool smoFlowerEquip(void* watcher, void* flower, void* sensor) SMO(_ZN24RocketFlowerEquipWatcher5equipEP12RocketFlowerPN2al9HitSensorE);
bool smoFlowerIsEquip(const void* watcher) SMO(_ZNK24RocketFlowerEquipWatcher7isEquipEv);
void smoFlowerEndEquip(void* watcher, bool isForced) SMO(_ZN24RocketFlowerEquipWatcher8endEquipEb);
bool smoIsMsgCapItemGet(const void* msg) SMO(_ZN2rs15isMsgCapItemGetEPKN2al9SensorMsgE);
bool smoIsMsgBindStart(const void* msg) SMO(_ZN2al14isMsgBindStartEPKNS_9SensorMsgE);
bool smoIsMsgBindInit(const void* msg) SMO(_ZN2al13isMsgBindInitEPKNS_9SensorMsgE);
bool smoIsMsgPutOnEquipment(const void* msg) SMO(_ZN2al25isMsgPlayerPutOnEquipmentEPKNS_9SensorMsgE);
bool smoIsMsgFlowerExtension(const void* msg) SMO(_ZN2rs26isMsgRocketFlowerExtensionEPKN2al9SensorMsgE);

// save files
void smoByamlIterCtor(void* iter) SMO(_ZN2al9ByamlIterC1Ev);
bool smoByamlGetIter(const void* iter, void* out, const char* key) SMO(_ZNK2al9ByamlIter15tryGetIterByKeyEPS0_PKc);
bool smoByamlGetBool(const void* iter, bool* out, const char* key) SMO(_ZNK2al9ByamlIter15tryGetBoolByKeyEPbPKc);
void smoByamlPushHash(void* writer, const char* key) SMO(_ZN2al11ByamlWriter8pushHashEPKc);
void smoByamlAddBool(void* writer, const char* key, bool value) SMO(_ZN2al11ByamlWriter7addBoolEPKcb);
void smoByamlPop(void* writer) SMO(_ZN2al11ByamlWriter3popEv);

// who hears the sounds
void smoListenerKeeperCtor(void* keeper, int num, const void* viewPos, const void* viewMtx, const void* projection, const void* target,
    const char* poser, float interior)
    SMO(_ZN2al16SeListenerKeeperC1EiPKN4sead7Vector3IfEEPKNS1_8Matrix34IfEEPKNS_10ProjectionES5_PKcf);
void smoListenerKeeperUpdate(void* keeper) SMO(_ZN2al16SeListenerKeeper6updateEv);
void smoListenerKeeperSetHolder(void* keeper, const void* playerHolder) SMO(_ZN2al16SeListenerKeeper15setPlayerHolderEPKNS_12PlayerHolderE);
void smoListenerKeeperStartPoser(void* keeper, const char* name, int step) SMO(_ZN2al16SeListenerKeeper18startListenerPoserEPKci);
void smoListenerSetParam(void* param, const void* viewPos, const void* viewMtx, const void* projection, const void* target)
    SMO(_ZN2al28SeListenerParamTargetViewPos8setParamEPKN4sead7Vector3IfEEPKNS1_8Matrix34IfEEPKNS_10ProjectionES5_);
float smoDistToListener(const void* shape, const float* pos, const void* listener)
    SMO(_ZNK2al7SeShape25calcDistToListenerFromPosEPKN4sead7Vector3IfEEPKNS_14IAudioListenerE);
}

// raw fields: the decomp's headers do not cover PlayerActorHakoniwa's layout yet
template <typename T>
T& field(void* obj, size offset) { return *reinterpret_cast<T*>(reinterpret_cast<u8*>(obj) + offset); }

// sead::Heap's virtual functions
inline size smoHeapMaxAllocatable(const void* heap) { return (*reinterpret_cast<size (***)(const void*, int)>(const_cast<void*>(heap)))[0x80 / 8](heap, 8); }
// of this thread; returns the one before (the manager itself does not matter)
inline void* smoSetCurrentHeap(void* heap) { return smoHeapMgrSetCurrent(nullptr, heap); }
inline void smoHeapDestroy(void* heap) { (*reinterpret_cast<void (***)(void*)>(heap))[0x20 / 8](heap); }

namespace off {
    // al::LiveActor
    constexpr size cSceneObjHolder = 0x20;      // al::IUseSceneObjHolder base
    constexpr size cCollisionUser = 0x38;       // al::IUseCollision base
    constexpr size cCameraUser = 0x30;          // al::IUseCamera base
    constexpr size cActorModelKeeper = 0x88;
    constexpr size cSensorKeeper = 0x98;
    // PlayerActorHakoniwa
    constexpr size cInput = 0x138;
    constexpr size cHackCap = 0x148;
    constexpr size cVtStartDemoPuppetable = 0x120, cVtEndDemoPuppetable = 0x128;    // of IUsePlayer...: PlayerActorBase's vtable
    constexpr size cDemoName = 0x08;                                // al::DemoDirector: of the one that runs
    constexpr size cSceneTalkState = 0x1f8;                         // StageScene
    constexpr size cTalkRequests = 0x20, cTalkRanking = 0x40, cTalkWorldMap = 0x50; // StageSceneStateTalk
    constexpr size cRankingNum = 0x68, cRankingNpcs = 0x70, cWorldMapRocket = 0xb8;
    constexpr size cEventActor = 0x08;                              // al::EventFlowExecutor
    constexpr size cNpcTalkWindows = 0x50;                          // NpcEventDirector: { kind, two TalkMessages }
    constexpr size cPushReceiver = 0x248;                           // PlayerActorHakoniwa
    constexpr size cModelHolder = 0x158;
    constexpr size cYoshiModelHolder = 0x110;                       // Yoshi
    constexpr size cAreaChecker = 0x180;
    constexpr size cDamageKeeper = 0x198;
    constexpr size cBindKeeper = 0x1f0;
    constexpr size cEquipmentUser = 0x200;     // PlayerEquipmentUser: who wears a rocket flower or Bowser's hat
    constexpr size cCarryKeeper = 0x1f8;
    constexpr size cRecovery = 0x270;           // PlayerRecoverySafetyPoint
    constexpr size cHackKeeper = 0x208;
    constexpr size cPlayerHack = 0x108;         // PlayerActorHakoniwa: its IUsePlayerHack
    constexpr size cPlayerBodySensor = 0x2c8;   // al::HitSensor*
    constexpr size cStateHack = 0x3a0;          // PlayerStateHack*
    constexpr size cBubbleCapTarget = 0x158;    // Bubble: CapTargetInfo*
    constexpr size cKoopaHacker = 0x110;        // Koopa: IUsePlayerHack*, whose he is
    constexpr size cKoopaPeach = 0x168, cKoopaPeachAnim = 0x170;        // on his shoulder; without her both are null
    constexpr size cKoopaStartQuat = 0x1a8, cKoopaStartTrans = 0x1b8;   // where he stands when the capture has begun
    constexpr size cKoopaCapTarget = 0x118;     // Koopa: CapTargetInfo*
    constexpr size cKeeperCap = 0x08;           // PlayerHackKeeper: HackCap*
    constexpr size cDimension = 0x120;          // IUseDimension base
    constexpr size cDimensionKeeper = 0x150;
    constexpr size cTrigger = 0x140;            // PlayerTrigger
    constexpr size cFallState = 0x350;          // PlayerStateFallHakoniwa
    constexpr size cFallFromStart = 0x6c;       // the stage began in mid-air: no controls until he lands
    constexpr size cFallArea = 0x70;            // or the area he fell into took them
    constexpr size cModelChanger = 0x160;       // +0x18: the visible model
    constexpr size cModelChangerModel = 0x18;
    constexpr size cAnimator = 0x168;
    constexpr size cAnimatorName = 0x28;
    constexpr size cCollider = 0x170;
    constexpr size cStateWait = 0x2d8;
    constexpr size cStateWallAir = 0x318;
    constexpr size cStatePoleClimb = 0x330;
    constexpr size cStateSwim = 0x370;
    constexpr size cCarrySensor = 0x28;         // PlayerCarryKeeper: what is held
    constexpr size cCarryBodySensor = 0x20;     // and his own sensor that holds it
    constexpr size cCarryIsUp = 0x4c;           // bool: over his head
    // al::HitSensor, al::HitSensorKeeper
    constexpr size cSensorHost = 0x40;
    constexpr size cSensorNum = 0x04;
    constexpr size cSensorArray = 0x08;
    // HackCap: what it is locked on to, its own sensor for that, and the target's CapTargetInfo
    constexpr size cCapTarget = 0x1d0;
    constexpr size cCapLockOnSensor = 0x1d8;
    constexpr size cCapTargetInfo = 0x228;
    constexpr size cActorResourceModel = 0xa0;                      // al::ActorResource
    constexpr size cModelKeeper = 0x88, cKeeperResource = 0x18;     // al::LiveActor; al::ModelKeeper: its ActorResource
    constexpr size cKeeperModelCtrl = 0x10, cKeeperWorldMtx = 0x58; // al::ModelKeeper: al::ModelCtrl*; where its bones are, a 3x4 matrix each
    constexpr size cModelSkeleton = 0x38;                           // nn::g3d::ModelObj (the first thing in al::ModelCtrl): SkeletonObj*
    constexpr size cSkeletonBones = 0x10, cSkeletonNum = 0x50;      // SkeletonObj: nn::g3d::ResBone*, how many
    constexpr size cSkeletonWorld = 0x20, cModelIsPoseNew = 0x161;  // where its bones are drawn: 4 columns each; al::ModelCtrl: calc has to place them
    constexpr size cActorName = 0x48, cSubActorKeeper = 0xe8;       // al::LiveActor
    constexpr size cDemoKeepStain = 0x151;                          // DemoPlayer: the scene asks for his dirt to stay
    constexpr size cTargetHackName = 0x08;
    constexpr ptr cNrvCapLockOn = 0x1d75b70;
    // PlayerHackKeeper
    constexpr size cHackPlayerSensor = 0x50;
    constexpr size cHackFlags = 0x58;           // 0x58..0x5e, one byte each
    constexpr size cHackDemoActive = 0x5a;
    constexpr size cHackInfo = 0x78;
    // PlayerHackKeeper, PlayerBindKeeper: the sensor of what the player has captured / is bound to
    constexpr size cHackActor = 0x68;
    constexpr size cHackSensor = 0x70;
    constexpr size cBindSensor = 0x08;
    // PlayerInput
    constexpr size cPoseAnalyzer = 0x78;        // its first field is the player number whose controller it reads
    constexpr size cInputDisableCount = 0x94;
    constexpr size cInputDisabled = 0x98;
    // PlayerDamageKeeper
    constexpr size cDamageInvalid = 0x10;
    constexpr size cDamageInvalidCount = 0x14;
    // PlayerHitPointData
    constexpr size cHitPoint = 0x0c;
    constexpr size cHasMaxUp = 0x10;
    constexpr size cIsKidsMode = 0x08;          // assist mode: six hearts
    constexpr size cIsNormalForced = 0x11;
    // StageSceneLayout, CounterLifeCtrl: where the gauge is (x, y, z), and where it is in assist mode
    constexpr size cLayoutLife = 0x20;
    constexpr size cLifeCounters = 0x18;        // CounterLife*[3]
    constexpr size cLifeTrans = 0x30;
    constexpr size cLifeTransKids = 0x3c;
    constexpr size cLayoutShine = 0x28;         // ShineCounter
    // Shine
    constexpr size cShineIsEmpty = 0x11c;       // collected before
    constexpr size cShineInfo = 0x120;
    constexpr size cShineType = 0x1a0;          // 0: normal, 1: in a 2D area, 2: multi moon
    constexpr size cShineQuest = 0x278;
    constexpr size cShineIsMain = 0x294;        // the story's
    constexpr size cShineEmptyModel = 0x2e0;    // LiveActor*, with the other one next, if it has both
    constexpr size cShineModel = 0x2e8;
    constexpr ptr cNrvShineRequestDemo = 0x1cbe5d8;
    constexpr ptr cNrvShineEnd = 0x1cbe538;
    // al::ExecutorListActorModelDrawBase, al::ExecutorListActorExecuteBase
    constexpr size cExecutorCapacity = 0x10;
    constexpr ptr cNrvCookatielMoveTurn = 0x1c5ab90;         // BossMagma's first one once its opening cutscene is over
    constexpr size cCookatielCenter = 0x1b0;                // BossMagma: the middle of its pot
    constexpr size cBubbleResetPos = 0x318;                 // Bubble: where it goes after a hit, and after the fight
    constexpr size cBubbleOnWave = 0x18c;                   // Bubble: on lava that has waves instead of a floor
    constexpr size cTableActiveNum = 0x10;                  // al::ExecuteTableHolderDraw and ...Update: their lists, those with something in them
    constexpr size cTableActive = 0x18;
    constexpr size cTableNum = 0x20;
    constexpr size cTableLists = 0x28;
    constexpr size cExecutorNum = 0x14;
    constexpr size cExecutorArray = 0x18;
    // al::SeDirector: al::SeListenerKeeper*; al::SeListenerKeeper: parameters, poser, sead::PtrArray of al::SeListener
    constexpr size cSeListeners = 0x08;
    constexpr size cListenerPoser = 0x08;
    constexpr size cListenerNum = 0x10;
    constexpr size cListenerArray = 0x18;
    constexpr size cListenerParamPos = 0x08;
    constexpr size cListenerParamHolder = 0x28;
    constexpr size cListenerInterior = 0xb4;
    // sead::LookAtCamera
    constexpr size cLookAtMtx = 0x08;
    constexpr size cLookAtPos = 0x38;
    constexpr size cLookAtTarget = 0x44;
    // al::SeShape: what its update computes, and the distance it ends with
    constexpr size cShapePos = 0x18;
    constexpr size cShapeState = 0x18, cShapeStateEnd = 0x74;
    constexpr size cShapeDistance = 0x70;
    // al::CameraPoser: int*, the view it is for
    constexpr size cPoserView = 0xa8;
    // PlayerInitInfo
    constexpr size cInitPort = 0x10;
    constexpr size cInitCostume = 0x18;
    constexpr size cInitCap = 0x20;
    constexpr size cInitSize = 0x48;
    // al::Scene: IUseCamera base, al::LiveActorKit; al::LiveActorKit: al::CameraDirector
    constexpr size cSceneAudioUser = 0x10;      // IUseAudioKeeper base
    constexpr size cSceneCameraUser = 0x18;
    constexpr size cSceneKit = 0x90;
    constexpr size cKitCameraDirector = 0x78;
    constexpr size cKitGraphics = 0x38;         // al::GraphicsSystemInfo*
    constexpr size cKitSensors = 0xa0;          // al::HitSensorDirector*: from 0x08 on, groups with s32 room, s32 number
    constexpr int cSensorGroups = 8;
    constexpr size cKitActors = 0xc8;           // al::LiveActorGroup*
    constexpr size cGroupMax = 0x10;
    constexpr size cGroupNum = 0x14;
    constexpr size cGroupArray = 0x18;
    constexpr size cTicketNum = 0x08;
    constexpr size cTicketMax = 0x0c;
    // al::ActorInitInfo
    constexpr size cInfoLayout = 0x10;
    constexpr size cInfoFactory = 0xc0;
    constexpr size cInfoViewIds = 0x100;
    // al::LiveActor
    constexpr size cCollisionParts = 0x80;
    constexpr size cShadowKeeper = 0xd0;
    // al::GraphicsSystemInfo: shadows (al::ShadowDirector) that the stage's setup counts and then makes; flags that something is new
    constexpr size cGraphicsShadows = 0xb0;
    constexpr size cShadowMasks = 0x08;
    constexpr size cShadowMaskNum = 0x844;      // 5 sizes, 4 categories each
    constexpr int cShadowMaskNums = 20;
    constexpr size cShadowMaps = 0x10;
    constexpr size cShadowMapNum = 0x68;
    constexpr size cGraphicsMaterials = 0x238;
    constexpr size cMaterialsChanged = 0x31;
    constexpr size cGraphicsLods = 0x990;
    constexpr size cLodsChanged = 0x01;
    // al::CameraDirector
    constexpr size cCameraNum = 0x08;
    constexpr size cCameraInfo = 0x10;          // al::SceneCameraInfo: s32 number, views*
    constexpr size cCameraCtrl = 0x18;          // al::SceneCameraCtrl
    constexpr size cCtrlRequests = 0x10;
    constexpr size cCameraUpdaters = 0x20;
    constexpr size cCameraSceneInfo = 0x30;     // al::CameraPoserSceneInfo
    constexpr size cCameraTickets = 0x38;       // al::CameraTicketHolder: tickets*, s32 number, s32 room
    // al::CameraPoserTower: what bosses change while it runs
    constexpr size cTowerDistance = 0x190;
    constexpr size cTowerMargin = 0x1a4;
    constexpr size cBossBattleNear = 0x198;     // al::CameraPoserBossBattle: may come near
    constexpr size cCameraTargets = 0x50;       // al::CameraTargetHolder: s32 number, targets*
    constexpr size cCameraStopJudge = 0x70;
    constexpr size cCameraAreaSwitchers = 0x90; // switchers*, s32 number, s32 capacity
    // al::CameraTargetHolder: what the camera should turn to
    constexpr size cTopSubTarget = 0x28;
    constexpr size cSubTargetChanged = 0x30;
    constexpr size cSubTargets = 0x38;          // s32 number, pointers at + 8
    constexpr size cPlacementSubTargets = 0x48;
    constexpr size cFlowerWatcherSize = 0x138;
    constexpr size cRequestCurves = 0x58;       // al::CameraRequestParamHolder: distances for equipment and bosses
    constexpr size cRequestsSize = 0x68;
    constexpr size cSceneInfoAreas = 0x08;
    constexpr size cSceneInfoRequests = 0x38;   // al::CameraRequestParamHolder
    constexpr size cSceneInfoCollide = 0x40;
    // al::CameraPoseUpdater
    constexpr size cUpdaterIsValid = 0x38;
    constexpr size cUpdaterView = 0x3c;
    constexpr size cUpdaterStopJudge = 0xd8;
    // al::ActorCameraTarget
    constexpr size cTargetActor = 0x10;
    // agl::RenderBuffer, agl::TextureData, al::ViewRenderer, al::GraphicsSystemInfo
    constexpr size cBufferColor = 0x20;
    constexpr size cTextureWidth = 0x30;
    constexpr size cTextureHeight = 0x32;
    constexpr size cTextureFormat = 0x54;
    constexpr size cTextureNvn = 0x58;
    constexpr size cGraphicsInterlace = 0x2c0;
    // al::DepthShadowMapDirector, al::DepthShadowMapInfo: the shadow maps that single actors have
    constexpr size cActorShadowNum = 0x20;
    constexpr size cActorShadowStatics = 0xa0;  // sead::PtrArray
    constexpr size cActorShadowInfos = 0x90;    // sead::PtrArray
    constexpr size cActorShadowOfInfo = 0x98;
    // al::DepthShadowDrawer: the sun's shadow maps
    constexpr size cSunShadowEnabled = 0x163;
    // al::UniformBlock
    constexpr size cBlockNum = 0x40;            // u8, how many buffers it has
    constexpr size cBlockIndex = 0x41;          // u8, the one in use
    constexpr size cBlockNext = 0x78;           // s32, the game's own index: 0 or 1
    constexpr size cBlockTag = 0x7c;            // padding, ours
    // agl::sdw::ShadowPrePass: what each view has of its own
    constexpr size cPrePassContexts = 0x1e0;
    constexpr size cPrePassContextSize = 0x1a78;
    // al::ActorDitherAnimator, al::BackHideDitherAnimator, ImomuDitherAnimator
    constexpr size cDitherActor = 0x10;
    constexpr size cDitherAlpha = 0x18;
    constexpr size cDitherAlphaNear = 0x20, cDitherAlphaFull = 0x24;
    constexpr size cDitherIsFar = 0x28, cDitherIsNear = 0x29;
    constexpr size cDitherIsPlayers = 0x2b;     // bool: hides and shows itself in a few frames, instead of fading by the distance
    constexpr size cDitherNearStart = 0x2c;
    constexpr size cModelAlpha = 0x178;         // al::ModelCtrl
    // al::MeshDrawer: what it draws
    constexpr size cMeshNum = 0x68, cMeshes = 0x70, cMeshModelCtrl = 0x18;
    // al::AreaCameraSwitcher
    constexpr size cSwitcherDirector = 0x10, cSwitcherView = 0x20, cSwitcherAreaNum = 0x24, cSwitcherIs2D = 0x38;
    constexpr size cCameraCollideInfo = 0x48, cCollideInfoIs2D = 0x10;     // al::CameraDirector's CameraTargetCollideInfoHolder
    constexpr size cFarDitherStart = 0x1c;      // al::FarDistanceDitherAnimator
    // agl::cull::OcclusionQuery: a box drawn by the GPU, which counts the pixels of it in front of what is drawn already
    constexpr size cQuerySlot = 0x08;           // u8: of the 3 results (one per frame), the one this frame writes
    constexpr size cQueryBlock = 0x40;          // agl::GPUMemBlockBase: the results, 0x20 bytes each
    constexpr size cQueryBlockSize = 0x50;
    constexpr size cQueryOfModel = 0x08;        // al::ModelOcclusionQuery
    constexpr size cPoserRailKeeper = 0x120;    // al::CameraPoser: al::RailKeeper*, 0 for a camera without a rail
    constexpr size cTextureMemory = 0x128;      // agl::TextureDataEx of the DynamicTextureAllocator: 0 if there was no room
    constexpr size cEffectComputeHolder = 0x398; // al::EffectSystem (al::ViewRenderer + 0x10): al::EffectShaderHolder*
    constexpr size cGraphicsOcclusion = 0x988;  // al::GraphicsSystemInfo: al::ModelOcclusionCullingDirector*
    constexpr size cOcclusionDrawer = 0x08;     // agl::cull::OcclusionQueryDrawer*
    constexpr size cDrawerQueryNum = 0x10;      // s32: the queries drawn this frame
    constexpr size cDrawerQueries = 0x18;
    // al::SubMeshRangeArray: two lists of the parts of a shape to draw (this frame's first), al::ModelCtrl
    constexpr size cRangeLists = 0x08;          // {s32 capacity; SubMeshRange* ranges at 0x08}*[2]
    constexpr size cModelShadows = 0x398;       // al::ShadowDirector*
    constexpr size cModelWorldMtx = 0x408;      // sead::Matrix34f*
    constexpr size cModelViewMtx = 0x410;       // sead::Matrix34f* of view 0, then of view 1
    // al::Effect, al::GodRayDirector
    constexpr size cEffectMtx = 0x38;           // al::JointMtxPtr
    constexpr size cEffectCamera = 0x50;
    constexpr size cGodRayCamera = 0x60;        // al::SceneCameraInfo*
    // al::ModelLodCtrl
    constexpr size cLodCamera = 0x00;           // al::IUseCamera*
    constexpr size cLodTrans = 0x08;
    constexpr size cLodMtx = 0x10;
    constexpr size cLodBox = 0x20;
    constexpr size cLodMode = 0x58;             // 0: distance to a point, 1: to a box
    constexpr ptr cNvnCopyTexture = 0x2473440;  // pfnc_nvnCommandBufferCopyTextureToTexture
    constexpr ptr cNvnClearTexture = 0x2473458; // pfnc_nvnCommandBufferClearTexture
    constexpr ptr cNvnSetScissor = 0x2473368;   // pfnc_nvnCommandBufferSetScissor
    // al::LayoutActor, and the icons over things of the world (BalloonIcon, al::BalloonMessage)
    constexpr size cLayoutUse = 8;              // al::IUseLayout base
    constexpr size cLayoutCameraUser = 0x20;    // al::IUseCamera base
    constexpr size cLayoutKeeper = 0xe0;
    constexpr size cLayoutAlive = 0x128;
    constexpr size cKeeperDrawContext = 0x30;
    constexpr size cIconJudge = 0x148;          // BalloonIcon: al::OcclusionCullingJudge*
    constexpr size cIconFade = 0x150;           // BalloonIcon: 1 in sight, 0 behind something
    constexpr ptr cNpcIconControl = 0x3a57c8;   // control() of the icons over characters (talk, feelings), which has no name
    constexpr size cNpcIconActor = 0x130;
    constexpr size cNpcIconOffset = 0x138;      // Vector3f
    constexpr ptr cNpcBubbleControl = 0x3a5860; // and of their speech bubbles
    constexpr size cNpcInfo = 0x38;             // NpcEventDirector: what its characters see of it (NpcSceneInfo)
    constexpr size cNpcCtrl = 0x40;             // NpcEventCtrlInfo
    constexpr size cNpcBalloons = 0x48;         // NpcBalloons
    constexpr size cCtrlInfo = 0x08;            // NpcEventCtrlInfo: the same NpcSceneInfo
    constexpr size cCtrlRequest = 0x38;         // the one balloon asked for in this frame
    constexpr size cCtrlRequestSize = 0x4a;
    constexpr size cNodeActor = 0x18;           // al::EventFlowNode
    constexpr size cNodeIsActive = 0x30;
    constexpr size cOrderIsInside = 0x08;       // al::BalloonOrderGroup: "the player" is near one of its characters
    constexpr size cOrderStep = 0x0c;           // and its turn: s32[3] with the number of characters between
    constexpr size cOrderCurrent = 0x14;
    constexpr size cMessagePane = 0x138;        // al::BalloonMessage: const char*
    constexpr size cMessageSub = 0x158;         // al::BalloonMessage: 0 in the main view
    constexpr size cSequentialLayout = 0x138;   // TreasureBoxSequential: the layout over it
    constexpr size cJudgeSlot = 0x20;           // of what an al::OcclusionCullingJudge points at: the newest of its 2 pictures
    // al::VastGridMeshDirector: what each view sees of the sea
    constexpr size cSeaViewNum = 0x38;
    constexpr size cSeaViews = 0x40;            // al::VastGridCulling**: first a camera* and a projection*
    constexpr ptr cTextureAllocator = 0x24744f8;
    constexpr ptr cSafeStringVtable = 0x1c4e0e8;
    constexpr ptr cViewportVtable = 0x1dcdab8;
    // main-relative addresses of PlayerActorHakoniwa's nerves
    constexpr ptr cNrvFall = 0x1d78910;
    // al::SwitchKeepOnAreaGroup and al::SwitchOnAreaGroup that ask whether the player is 2D: their vtables
    constexpr ptr cVtKoopaCapPlayer = 0x1c6ce30;                // Bowser's hat, as a player wears it
    constexpr size cKoopaCapUser = 0x138;                       // the PlayerEquipmentUser of who does
    constexpr ptr cVtKeepOn2DArea = 0x1c4f7e8, cVtKeepOn2DNoPipeArea = 0x1c4f828, cVtOn2DArea = 0x1c4f8e8;
    constexpr ptr cLauncherBubble = 0x108;       // BubbleLauncher: the Lava Bubble in there
    constexpr ptr cNrvWait = 0x1d78918;
    constexpr ptr cNrvSwim = 0x1d789a8;
    constexpr ptr cNrvHangs[] = { 0x1d78958, 0x1d78960, 0x1d78968, 0x1d78970 };     // sliding down a wall, on a ledge, under a ceiling, on a pole
    constexpr size cJudgeHangs[] = { 0x408, 0x498, 0x4d0, 0x4d8, 0x4f8 };           // whether he starts to: ceiling, pole, ledge (2), wall
    constexpr size cDemoSuit = 0x178, cDemoHat = 0x1d0, cDemoCapHat = 0x170;        // DemoPlayer, DemoPlayerCap: sead::FixedSafeString
    constexpr ptr cNrvSpinCap = 0x1d78940;
    constexpr ptr cIsCarryBanned = 0x429b44;    // bool (player, bindKeeper, stateWallAir, stateSwim, statePoleClimb)
    constexpr ptr cNrvDamage = 0x1d789b0, cNrvDamageFire = 0x1d789c0;
    constexpr ptr cNrvNoMoonPose[] = { cNrvDamage, cNrvDamageFire, 0x1d78990, 0x1d78998, 0x1d789f0 };   // and sinking in sand, a sand geyser, a pit
    constexpr size cJudgeLifts[] = { 0x468, 0x410 };                                // whether he starts to: rise in an updraft, swim
    constexpr size cJudgeCapThrows[] = { 0x4a8, 0x4c0 };                            // they remember the button for some frames
    constexpr ptr cNrvHack = 0x1d789d0;
    constexpr ptr cNrvAbyss = 0x1d789f0;
    constexpr ptr cNrvDemo = 0x1d789f8;
    constexpr ptr cNrvDead = 0x1d78a00;
}

// al::PlayerHolder (from the decomp)
struct PlayerHolder {
    struct Entry {
        void* actor;
        void* rumble;
    };
    Entry* entries;
    s32 capacity;
    s32 num;
};
