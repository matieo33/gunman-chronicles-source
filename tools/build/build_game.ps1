<#
Builds the Gunman game DLLs: the SDK of build_sdk.ps1 (run that first) plus src/ and the changes listed below.

  pwsh -File build_game.ps1 [-Sdk C:\Dev\source-sdk-2013-sp] [-Out C:\Dev\gunman_test\bin] [-Jobs 12] [-Original <folder>] [-SkipLogic]

-Original: the reconstructed game code, if it is not in this checkout. -SkipLogic: without
gunman_logic.dll and the launcher, which native maps do not need.

The game itself is gunman_logic.dll, built from sdk-decomps-gunman-chronicles by tools/logic/build_logic.py. The Source
DLLs only need a few of its headers; this repository holds no copy of them.
#>
param([string]$Sdk = 'C:\Dev\source-sdk-2013-sp', [string]$Out, [int]$Jobs = 12,
    [string]$Original, [switch]$SkipLogic)
$ErrorActionPreference = 'Stop'
$repo = (Resolve-Path "$PSScriptRoot\..\..").Path
$src = "$Sdk\src"

# Only write what changed, so the compiler only rebuilds that.
function Copy-Changed($From, $To) {
    if ((Test-Path $To) -and (Get-FileHash $From).Hash -eq (Get-FileHash $To).Hash) { return }
    New-Item -ItemType Directory -Force (Split-Path $To) | Out-Null
    Copy-Item $From $To -Force
    (Get-Item $To).LastWriteTime = Get-Date
}
Get-ChildItem "$repo\src" -Recurse -File | ForEach-Object { Copy-Changed $_.FullName "$src$($_.FullName.Substring("$repo\src".Length))" }
$original = if ($Original) { $Original } else { "$repo\sdk-decomps-gunman-chronicles" }
foreach ($f in 'pm_shared\pm_math.c', 'pm_shared\pm_shared.h', 'pm_shared\pm_defs.h', 'pm_shared\pm_info.h', 'pm_shared\pm_movevars.h',
    'common\mathlib.h', 'common\const.h', 'common\usercmd.h', 'common\pmtrace.h') {
    Copy-Changed "$original\$f" "$src\game\shared\gunman\original\$(Split-Path $f -Leaf)"
}
$goldsrc = "$src\game\server\gunman\goldsrc\original"
foreach ($f in (Get-ChildItem "$original\engine" -File -Filter *.h | ForEach-Object { "engine\$($_.Name)" }) + 'common\const.h', 'common\event_args.h', 'common\in_buttons.h', 'common\usercmd.h', 'common\cvardef.h', 'common\crc.h') {
    Copy-Changed "$original\$f" "$goldsrc\engine\$(Split-Path $f -Leaf)"
}
foreach ($f in 'crc.h', 'const.h') { Copy-Changed "$original\common\$f" "$goldsrc\common\$f" }

# Changes to Valve's files: file, old text, new text. Every one is a value or a hook from the original game.
$t = "`t"
$changes = @(
    # the original game runs the player; see src/game/server/gunman/gm_host.h
    , @('game\server\player.h', "friend class CHL2GameMovement;", "friend class CHL2GameMovement; friend class CGunmanPlayer; friend class CGnMovement; friend class CGnPlayer; friend class CGnStart;")
    , @('game\server\player.cpp', "${t}m_touchedPhysObject = false;", "${t}extern bool GM_RunPlayerCommand( CBasePlayer *, CUserCmd * );`n${t}if ( GM_RunPlayerCommand( this, ucmd ) )`n$t${t}return;`n${t}m_touchedPhysObject = false;")
    , @('game\server\player.cpp', "void CBasePlayer::CommitSuicide( bool bExplode /*= false*/, bool bForce /*= false*/ )`n{", "extern bool GM_KillPlayer();`nvoid CBasePlayer::CommitSuicide( bool bExplode /*= false*/, bool bForce /*= false*/ )`n{`n${t}if ( GM_KillPlayer() )`n$t${t}return;")
    , @('game\server\client.cpp', "${t}const char *pCmd = args[0];`n`n$t// Is the client spawned yet?`n${t}if ( !pPlayer )`n$t${t}return;", "${t}extern bool GM_ClientCommand( const CCommand & );`n${t}const char *pCmd = args[0];`n`n$t// Is the client spawned yet?`n${t}if ( !pPlayer || GM_ClientCommand( args ) )`n$t${t}return;")
    # engine default, read from the running original; the client leans the view with it
    , @('game\shared\movevars_shared.cpp', '"sv_rollangle", "0"', '"sv_rollangle", "2"')
    # cl_dll/view.cpp: head bob and stairs
    , @('game\shared\baseplayer_shared.cpp', "$t${t}SmoothViewOnStairs( eyeOrigin );", "#ifdef CLIENT_DLL`n$t${t}extern void GM_CalcView( C_BasePlayer *, Vector & );`n$t${t}GM_CalcView( this, eyeOrigin );`n#endif")
    # HL2 also moves the weapon forward, aside and up with the pitch of the view; the original's view.cpp does not. 0: a weapon of the original
    , @('game\shared\baseviewmodel_shared.cpp', "${t}${t}origin = vOriginalOrigin;`n${t}${t}angles = vOriginalAngles;`n", "${t}${t}origin = vOriginalOrigin;`n${t}${t}angles = vOriginalAngles;`n${t}${t}return;`n")
    , @('game\shared\hl2\basehlcombatweapon_shared.cpp', '"cl_bob","0.002"', '"cl_bob","0.01"')
    , @('game\shared\baseplayer_shared.cpp', "${t}CalcViewRoll( eyeAngles );`n`n$t// Apply punch angle`n${t}VectorAdd( eyeAngles, m_Local.m_vecPunchAngle, eyeAngles );", "#ifdef CLIENT_DLL`n${t}extern bool GM_CalcViewAngles( C_BasePlayer *, QAngle & );`n${t}if ( !IsLocalPlayer() || !GM_CalcViewAngles( this, eyeAngles ) )`n#endif`n${t}{`n$t${t}CalcViewRoll( eyeAngles );`n$t${t}VectorAdd( eyeAngles, m_Local.m_vecPunchAngle, eyeAngles );`n${t}}")
    # cl_dll/message.cpp, MessageAdd: one text at a time, a new one replaces the old, even one that does not exist
    , @('game\client\message.cpp', "${t}float time = gpGlobals->curtime;`n`n${t}client_textmessage_t *pMessage = NULL;", "${t}float time = gpGlobals->curtime;`n${t}for ( i = 0; i < maxHUDMessages; i++ )`n$t${t}m_pMessages[i] = NULL;`n`n${t}client_textmessage_t *pMessage = NULL;")
    # the eye height of the original counts at once: it stands up in one step, together with the flag, which is not smoothed either
    , @('game\client\c_baseplayer.cpp', "${t}AddVar( &m_vecViewOffset, &m_iv_vecViewOffset, LATCH_SIMULATION_VAR );`n", "")
    # "Saved..." goes to the original's HUD, see src/game/client/gunman/gm_hud.cpp
    , @('game\client\message.cpp', "void DispatchHudText( const char *pszText )`n{", "extern bool GM_HudText( const char * );`nvoid DispatchHudText( const char *pszText )`n{`n${t}if ( GM_HudText( pszText ) )`n$t${t}return;")
    # the paths of HL2's own monsters: the original's monsters use the original's .nod files, which its DLL reads and makes itself
    , @('game\server\ai_networkmanager.cpp', "void CAI_NetworkManager::DelayedInit( void )`n{", "extern bool GM_LevelRunning();`nvoid CAI_NetworkManager::DelayedInit( void )`n{`n${t}if ( GM_LevelRunning() )`n${t}{`n$t${t}SetThink( NULL );`n$t${t}return;`n${t}}")
    # the original client DLL, see src/game/client/gunman/gm_hud.cpp: its messages, its input, its field of view (the weapon in the hand has the same)
    , @('game\shared\hl2\hl2_usermessages.cpp', "${t}usermessages->Register( `"Geiger`", 1 );", "${t}usermessages->Register( `"Gunman`", -1 );`n${t}usermessages->Register( `"Geiger`", 1 );")
    , @('game\client\in_main.cpp', "${t}cmd->tick_count = gpGlobals->tickcount;`n`n${t}QAngle viewangles;", "${t}cmd->tick_count = gpGlobals->tickcount;`n`n${t}extern void GM_BeginMove( float, bool );`n${t}GM_BeginMove( input_sample_frametime, active );`n${t}QAngle viewangles;")
    , @('game\client\in_main.cpp', "${t}m_flLastForwardMove = cmd->forwardmove;", "${t}extern void GM_EndMove( CUserCmd * );`n${t}GM_EndMove( cmd );`n${t}m_flLastForwardMove = cmd->forwardmove;")
    , @('game\client\c_baseplayer.cpp', "float C_BasePlayer::GetFOV( void )`n{", "extern bool GM_GetFOV( float & );`nfloat C_BasePlayer::GetFOV( void )`n{`n${t}float gmfov;`n${t}if ( IsLocalPlayer() && GM_GetFOV( gmfov ) )`n$t${t}return gmfov;")
    , @('game\client\view.cpp', "view.fovViewmodel = g_pClientMode->GetViewModelFOV() - flFOVOffset;", "view.fovViewmodel = view.fov;")
    # the free camera of a replay (cl_demoviewoverride) follows the original client's keys, see src/game/client/gunman/gm_hud.cpp
    , @('game\client\view.cpp', "${t}input->ExtraMouseSample( gpGlobals->absoluteframetime, true );`n", "${t}input->ExtraMouseSample( gpGlobals->absoluteframetime, true );`n${t}extern void GM_DemoMove( float, float * );`n${t}float gmway[3];`n${t}GM_DemoMove( gpGlobals->absoluteframetime, gmway );`n")
    , @('game\client\view.cpp', "${t}origin = s_DemoView;`n", "${t}s_DemoView += speed * ( gmway[0] * forward + gmway[1] * right + gmway[2] * Vector( 0, 0, 1 ) );`n`n${t}origin = s_DemoView;`n")
    # the original's effects in the world, see src/game/client/gunman/gm_effects.cpp
    , @('game\client\viewrender.cpp', "nDetailLeafCount, pDetailLeafList );`n`n${t}// Reset the blend state.`n${t}render->SetBlend( 1 );`n}", "nDetailLeafCount, pDetailLeafList );`n`n${t}// Reset the blend state.`n${t}render->SetBlend( 1 );`n${t}extern void GM_DrawEffects();`n${t}if ( !bInSkybox && !bShadowDepth )`n$t${t}GM_DrawEffects();`n}")
    , @('game\client\viewrender.cpp', "void CRendering3dView::DrawTranslucentRenderables( bool bInSkybox, bool bShadowDepth )`n{", "extern void GM_DrawWallLights();`nvoid CRendering3dView::DrawTranslucentRenderables( bool bInSkybox, bool bShadowDepth )`n{`n${t}if ( !bInSkybox && !bShadowDepth )`n${t}${t}GM_DrawWallLights();")
    # the original's fog under water
    , @('game\client\viewrender.cpp', "void CRendering3dView::EnableWorldFog( void )`n{`n${t}VPROF(`"CViewRender::EnableWorldFog`");`n${t}CMatRenderContextPtr pRenderContext( materials );`n", "extern bool GM_WaterFog( float *, float &, float & );`nvoid CRendering3dView::EnableWorldFog( void )`n{`n${t}VPROF(`"CViewRender::EnableWorldFog`");`n${t}CMatRenderContextPtr pRenderContext( materials );`n${t}float gmcolor[3], gmstart, gmend;`n${t}if ( GM_WaterFog( gmcolor, gmstart, gmend ) )`n${t}{`n${t}${t}pRenderContext->FogMode( MATERIAL_FOG_LINEAR );`n${t}${t}pRenderContext->FogColor3fv( gmcolor );`n${t}${t}pRenderContext->FogStart( gmstart );`n${t}${t}pRenderContext->FogEnd( gmend );`n${t}${t}pRenderContext->FogMaxDensity( 1 );`n${t}${t}return;`n${t}}`n")
    # the original's loading screen keeps the last picture, see src/game/client/gunman/gm_loading.cpp
    , @('game\client\viewrender.cpp', "$t${t}render->VGui_Paint( PAINT_INGAMEPANELS );`n", "$t${t}render->VGui_Paint( PAINT_INGAMEPANELS );`n$t${t}extern void GM_KeepPicture();`n$t${t}GM_KeepPicture();`n")
    # a film that still plays when the game is closed has to end before the sound does
    , @('game\client\vgui_video.cpp', "VideoPanel::VideoPanel( unsigned int nXPos", "static CUtlVector<VideoPanel *> s_gunmanFilms;`nvoid GM_CloseFilms()`n{`n${t}if ( !s_gunmanFilms.Count() )`n$t${t}return;`n${t}vgui::input()->ReleaseAppModalSurface();`n${t}vgui::surface()->RestrictPaintToSinglePanel( NULL );`n${t}enginesound->NotifyEndMoviePlayback();`n${t}while ( s_gunmanFilms.Count() )`n$t${t}delete s_gunmanFilms[0];`n}`n`nVideoPanel::VideoPanel( unsigned int nXPos")
    , @('game\client\vgui_video.cpp', "${t}m_szExitCommand[0] = '\0';`n", "${t}m_szExitCommand[0] = '\0';`n${t}s_gunmanFilms.AddToTail( this );`n")
    , @('game\client\vgui_video.cpp', "VideoPanel::~VideoPanel( void )`n{", "VideoPanel::~VideoPanel( void )`n{`n${t}s_gunmanFilms.FindAndRemove( this );")
    # a click ends a film, as Escape does
    , @('game\client\vgui_video.cpp', "${t}SetMouseInputEnabled( false );", "${t}SetMouseInputEnabled( true );")
    , @('game\client\vgui_video.h', "${t}virtual void OnKeyCodePressed( vgui::KeyCode code );", "${t}virtual void OnKeyCodePressed( vgui::KeyCode code );`n${t}virtual void OnMousePressed( vgui::MouseCode ) { OnClose(); }")
    # captions switched off while one was still being loaded: Valve's Reset() empties the list that ProcessAsyncWork is going through, and the game crashes
    , @('game\client\hud_closecaption.cpp', "$t${t}if ( !closecaption.GetBool() )`n$t${t}{`n$t$t${t}Reset();`n$t$t${t}return;", "$t${t}if ( !closecaption.GetBool() )`n$t${t}{`n$t$t${t}return;")
    # HL2's own HUD stays away when the original's is there
    , @('game\client\clientmode_shared.cpp', "${t}if ( m_pViewport->IsVisible() != cl_drawhud.GetBool() )`n${t}{`n${t}${t}m_pViewport->SetVisible( cl_drawhud.GetBool() );", "${t}extern bool GM_HasHud();`n${t}const bool drawhud = cl_drawhud.GetBool() && !GM_HasHud();`n${t}if ( m_pViewport->IsVisible() != drawhud )`n${t}{`n${t}${t}m_pViewport->SetVisible( drawhud );")
    # the original's near plane (hw.dll 1002F297); with Source's 7 one sees through a wall that is close and at an angle
    , @('game\client\view.cpp', "${t}return VIEW_NEARZ;", "${t}return 4;")
    # its far end, the sky's too: "MaxRange" of the map (hw.dll 1002F287)
    , @('game\client\view.cpp', "float CViewRender::GetZFar()`n{", "extern bool GM_ZFar( float & );`nfloat CViewRender::GetZFar()`n{`n${t}float gmfar;`n${t}if ( r_farz.GetFloat() < 1 && GM_ZFar( gmfar ) )`n$t${t}return gmfar;")
    # the native trial (docs/NATIVE_TRIAL.md): its movement, player and ammunition; a map without "gunman_native" gets Valve's
    , @('game\shared\hl2\hl_gamemovement.cpp', "${t}static CHL2GameMovement g_GameMovement;`n${t}IGameMovement *g_pGameMovement = ( IGameMovement * )&g_GameMovement;`n", "#ifdef CLIENT_DLL`n${t}static CHL2GameMovement g_GameMovement;`n${t}IGameMovement *g_pGameMovement = ( IGameMovement * )&g_GameMovement;`n")
    , @('game\shared\hl2\hl_gamemovement.cpp', "${t}EXPOSE_SINGLE_INTERFACE_GLOBALVAR(CGameMovement, IGameMovement,INTERFACENAME_GAMEMOVEMENT, g_GameMovement );", "${t}EXPOSE_SINGLE_INTERFACE_GLOBALVAR(CGameMovement, IGameMovement,INTERFACENAME_GAMEMOVEMENT, g_GameMovement );`n#endif")
    , @('game\server\ai_basenpc.h', "${t}void$t$t$t${t}ResolveActivityToSequence(Activity NewActivity, int &iSequence, Activity &translatedActivity, Activity &weaponActivity);`n", "protected:`n${t}virtual void$t${t}ResolveActivityToSequence(Activity NewActivity, int &iSequence, Activity &translatedActivity, Activity &weaponActivity);`nprivate:`n")
    # the original's monsters end a thought with the task they were at; Source's go on to the next one at once (schedule.cpp: MaintainSchedule)
    , @('game\server\ai_basenpc.h', "${t}void$t$t$t${t}MaintainSchedule( void );`n", "${t}void$t$t$t${t}MaintainSchedule( void );`npublic:`n${t}virtual bool$t$t${t}EndsThoughtWithTask() { return false; }`nprotected:`n")
    # and play an animation to its end; Source's stop when the next one would be blended in
    , @('game\server\baseanimating.h', "float	GetLastVisibleCycle( CStudioHdr *pStudioHdr, int iSequence );", "virtual float	GetLastVisibleCycle( CStudioHdr *pStudioHdr, int iSequence );")
    , @('game\server\ai_pathfinder.cpp', "bool CAI_Pathfinder::UseStrongOptimizations()`n{`n", "extern bool GN_Native();`nextern bool GN_Triangulate( CAI_BaseNPC *npc, const Vector &start, const Vector &end, float blocked, const CBaseEntity *target, Vector *apex );`nbool CAI_Pathfinder::UseStrongOptimizations()`n{`n${t}if ( GN_Native() )`n$t${t}return false;`n")
    , @('game\server\ai_pathfinder.cpp', "${t}if ( GetOuter()->IsFlaggedEfficient() )`n$t${t}return false;`n`n${t}Assert( pApex );`n", "${t}if ( GN_Native() && navType == NAV_GROUND )`n$t${t}return GN_Triangulate( GetOuter(), vecStart, vecEndIn, flDistToBlocker, pTargetEnt, pApex );`n${t}if ( GetOuter()->IsFlaggedEfficient() )`n$t${t}return false;`n`n${t}Assert( pApex );`n")
    , @('game\server\ai_basenpc_schedule.cpp', "$t$t$t${t}if ( !TaskIsComplete() )`n$t$t$t${t}{`n$t$t$t$t${t}bStopProcessing = true;", "$t$t$t${t}if ( !TaskIsComplete() || EndsThoughtWithTask() )`n$t$t$t${t}{`n$t$t$t$t${t}bStopProcessing = true;")
    , @('game\server\hl2\hl2_player.cpp', "LINK_ENTITY_TO_CLASS( player, CHL2_Player );", "")
    , @('game\shared\beam_shared.cpp', "SendPropFloat${t}(SENDINFO(m_fAmplitude),${t}8,", "SendPropFloat${t}(SENDINFO(m_fAmplitude),${t}16,")
    , @('game\server\te_basebeam.cpp', "SENDINFO(m_fAmplitude), 8,", "SENDINFO(m_fAmplitude), 16,")
    , @('game\client\c_te_legacytempents.cpp', "void CTempEnts::PlaySound ( C_LocalTempEntity *pTemp, float damp )`n{", "bool GN_TempSound( C_LocalTempEntity *entity, float damp );`nvoid CTempEnts::PlaySound ( C_LocalTempEntity *pTemp, float damp )`n{`n${t}if ( GN_TempSound( pTemp, damp ) )`n${t}${t}return;")
    , @('game\server\hl2\hl2_player.cpp', "$t${t}EmitSound( `"HL2Player.PickupWeapon`" );`n", "")
    , @('game\client\c_basecombatweapon.cpp', "$t$t$t${t}pPlayer->EmitSound( `"Player.PickupWeapon`" );`n", "$t$t$t${t}; // HL2's sound and caption`n")
    , @('game\shared\hl2\hl2_gamerules.cpp', "$t${t}def.AddAmmoType(`"AR2`",", "$t${t}for ( int gm = 1; gm < GN_AMMO; gm++ )`n$t$t${t}def.AddAmmoType( g_gnAmmo[gm].name, g_gnAmmo[gm].damage, TRACER_NONE, 0, 0, g_gnAmmo[gm].max, 0, 0 );`n$t${t}def.AddAmmoType(`"AR2`",")
    , @('game\shared\hl2\hl2_gamerules.cpp', "#include `"hl2_shareddefs.h`"`n", "#include `"hl2_shareddefs.h`"`n#include `"gunman/native/gn_ammo.h`"`n")
    # its scripts begin and wait as the original's (gn_script.cpp); there are three more ways to take one's place
    , @('game\server\scripted.h', "${t}void InputMoveToPosition( inputdata_t &inputdata );", "${t}void InputMoveToPosition( inputdata_t &inputdata );`n${t}void InputGunmanUse( inputdata_t &inputdata );`n${t}void GnSpawn();`n${t}CanPlaySequence_t GnCanPlay( CAI_BaseNPC *npc, int interrupt );`n${t}void GnDelay( bool delay );`n${t}bool GnIsTime();`n${t}int GnMoveTo() const { return m_fMoveTo; }`n${t}bool m_gnControl, m_gnFollows;`n${t}int m_gnCorpse;")
    , @('game\server\scripted.cpp', "${t}DEFINE_INPUTFUNC( FIELD_VOID, `"BeginSequence`", InputBeginSequence ),", "${t}DEFINE_INPUTFUNC( FIELD_VOID, `"BeginSequence`", InputBeginSequence ),`n${t}DEFINE_INPUTFUNC( FIELD_VOID, `"GunmanUse`", InputGunmanUse ),`n${t}DEFINE_KEYFIELD( m_gnControl, FIELD_BOOLEAN, `"m_bAbsoluteControl`" ),`n${t}DEFINE_KEYFIELD( m_gnCorpse, FIELD_INTEGER, `"corpse_offset`" ),")
    , @('game\server\scripted.cpp', "${t}m_sequenceStarted = false;`n${t}m_startTime = 0;`n${t}m_hNextCine = NULL;`n", "${t}m_sequenceStarted = false;`n${t}m_startTime = 0;`n${t}m_hNextCine = NULL;`n${t}extern bool GN_Native();`n${t}if ( GN_Native() )`n${t}${t}GnSpawn();`n")
    , @('game\server\scripted.cpp', "pNPC->CanPlaySequence( FCanOverrideState(), interrupt )", "GnCanPlay( pNPC, interrupt )")
    , @('game\server\scripted.cpp', "${t}Assert( !m_bWaitForBeginSequence );`n", "${t}Assert( !m_bWaitForBeginSequence );`n${t}extern bool GN_Native();`n${t}if ( GN_Native() )`n${t}${t}return GnIsTime();`n")
    , @('game\server\scripted.cpp', "void CAI_ScriptedSequence::DelayStart( bool bDelay )`n{`n", "void CAI_ScriptedSequence::DelayStart( bool bDelay )`n{`n${t}extern bool GN_Native();`n${t}if ( GN_Native() )`n${t}{`n${t}${t}GnDelay( bDelay );`n${t}${t}return;`n${t}}`n")
    , @('game\server\scripted.cpp', "${t}${t}pCineTarget->m_iDelay = 0;`n", "${t}${t}extern bool GN_Native();`n${t}${t}if ( !GN_Native() )`n${t}${t}${t}pCineTarget->m_iDelay = 0;`n")
    , @('game\server\ai_basenpc.cpp', "${t}${t}${t}origin.z += 1;`n", "${t}${t}${t}origin.z += 1;`n${t}${t}${t}if ( pOldCine->m_gnCorpse )`n${t}${t}${t}${t}origin.z = new_origin.z - pOldCine->m_gnCorpse;`n")
    # what breaks on them breaks as in the original (gn_break.cpp), and nobody bleeds where he is hit: the original's message for it is commented out
    , @('game\server\func_break.h', "${t}void DamageSound( void );`n", "${t}void DamageSound( void );`n${t}void GnPrecache();`n${t}void GnDamageSound();`n${t}void GnTraceAttack( const trace_t &tr );`n${t}void GnDie();`n")
    , @('game\server\func_break.cpp', "void CBreakable::Precache( void )`n{`n", "void CBreakable::Precache( void )`n{`n${t}extern bool GN_Native();`n${t}if ( GN_Native() )`n${t}{`n${t}${t}GnPrecache();`n${t}${t}return;`n${t}}`n")
    , @('game\server\func_break.cpp', "void CBreakable::DamageSound( void )`n{`n", "void CBreakable::DamageSound( void )`n{`n${t}extern bool GN_Native();`n${t}if ( GN_Native() )`n${t}{`n${t}${t}GnDamageSound();`n${t}${t}return;`n${t}}`n")
    , @('game\server\func_break.cpp', "void CBreakable::Die( void )`n{`n", "void CBreakable::Die( void )`n{`n${t}extern bool GN_Native();`n${t}if ( GN_Native() )`n${t}{`n${t}${t}GnDie();`n${t}${t}return;`n${t}}`n")
    , @('game\server\func_break.cpp', "${t}// random spark if this is a 'computer' object`n${t}if (random->RandomInt(0,1) )", "${t}extern bool GN_Native();`n${t}if ( GN_Native() )`n${t}${t}GnTraceAttack( *ptr );`n${t}// random spark if this is a 'computer' object`n${t}else if (random->RandomInt(0,1) )")
    , @('game\server\func_break.cpp', "${t}const char${t}*soundname;`n${t}soundname = MaterialSound( soundMaterial );", "${t}extern bool GN_Native();`n${t}extern void GN_MaterialSound( CBaseEntity *entity, int material, float volume );`n${t}if ( GN_Native() )`n${t}{`n${t}${t}GN_MaterialSound( CBaseEntity::Instance( entindex ), soundMaterial, volume );`n${t}${t}return;`n${t}}`n${t}const char${t}*soundname;`n${t}soundname = MaterialSound( soundMaterial );")
    , @('game\shared\collisionproperty.h', "${t}void${t}${t}${t}SetSurroundingBoundsType(", "${t}int${t}${t}${t}${t}GetSurroundingBoundsType() const { return m_nSurroundType; }`n${t}void${t}${t}${t}SetSurroundingBoundsType(")
    , @('game\shared\util_shared.cpp', "void UTIL_BloodDrips( const Vector &origin, const Vector &direction, int color, int amount )`n{`n", "extern bool GN_Native();`nvoid UTIL_BloodDrips( const Vector &origin, const Vector &direction, int color, int amount )`n{`n${t}if ( GN_Native() )`n${t}${t}return;`n")
    , @('game\client\c_te_legacytempents.cpp', "${t}if ( count > func_break_max_pieces.GetInt() )`n${t}{", "${t}if ( count > func_break_max_pieces.GetInt() && !GN_Native() )`n${t}{")
    , @('game\client\c_te_legacytempents.cpp', "${t}${t}${t}pTemp->bounceFactor = 0.3f;", "${t}${t}${t}pTemp->bounceFactor = GN_Native() ? 1 : 0.3f;")
    , @('game\client\c_te_legacytempents.cpp', "ConVar func_break_max_pieces(", "extern bool GN_Native();`nConVar func_break_max_pieces(")
    # sounds on them stop with the game when it is paused, as in the original
    , @('game\shared\SoundEmitterSystem.cpp', "${t}${t}${t}ep.m_nFlags,`n${t}${t}${t}params.pitch,", "${t}${t}${t}GN_SoundFlags( ep.m_nFlags ),`n${t}${t}${t}params.pitch,")
    , @('game\shared\SoundEmitterSystem.cpp', "${t}${t}${t}${t}ep.m_nFlags, `n${t}${t}${t}${t}ep.m_nPitch, ", "${t}${t}${t}${t}GN_SoundFlags( ep.m_nFlags ), `n${t}${t}${t}${t}ep.m_nPitch, ")
    # and its monsters look at what is around them only when the player is near, at the start as well
    , @('game\server\ai_basenpc.cpp', "${t}${t}bool bForcedGather = m_bForceConditionsGather;", "${t}${t}bool bForcedGather = m_bForceConditionsGather && !GN_Native();")
    # its monsters see through what is not drawn solid (SV_ClipToLinks with trace_flags, hw.dll): panes, fences and force fields that can be broken or switched off
    , @('game\shared\util_shared.cpp', "${t}if ( !pEntity->BlocksLOS() )`n${t}${t}return false;`n", "${t}if ( !pEntity->BlocksLOS() )`n${t}${t}return false;`n${t}extern bool GN_Native();`n${t}if ( GN_Native() && pEntity->GetRenderMode() != kRenderNormal && !( pEntity->GetFlags() & FL_WORLDBRUSH ) )`n${t}${t}return false;`n")
    , @('game\shared\baseentity_shared.cpp', "${t}if ( FStrEq( szKeyName, `"disableshadows`" ))`n${t}{`n${t}${t}int val", "${t}if ( FStrEq( szKeyName, `"gn_seethrough`" ) )`n${t}{`n${t}${t}SetBlocksLOS( false );`n${t}${t}return true;`n${t}}`n${t}if ( FStrEq( szKeyName, `"disableshadows`" ))`n${t}{`n${t}${t}int val")
    # its monsters measure how far an enemy is as the original (CheckEnemy), and with their teeth and claws to his side (CheckAttacks): absmin and absmax are a unit larger
    , @('game\server\ai_basenpc.cpp', "${t}if ( (capability & bits_CAP_WEAPON_MELEE_ATTACK1) && bWeaponIsReady)`n", "${t}if ( GN_Native() )`n${t}${t}flDist -= pTarget->CollisionProp()->OBBSize().x / 2 + 1;`n${t}if ( (capability & bits_CAP_WEAPON_MELEE_ATTACK1) && bWeaponIsReady)`n")
    , @('game\server\ai_basenpc.cpp', "float CAI_BaseNPC::EnemyDistance( CBaseEntity *pEnemy )`n{`n", "float CAI_BaseNPC::EnemyDistance( CBaseEntity *pEnemy )`n{`n${t}if ( GN_Native() )`n${t}{`n${t}${t}extern float GN_EnemyDistance( CBaseEntity *monster, CBaseEntity *enemy );`n${t}${t}return GN_EnemyDistance( this, pEnemy );`n${t}}`n")
    # a colour counts for a model's shell of light only, not for the model itself
    , @('game\client\c_baseentity.cpp', "void C_BaseEntity::GetColorModulation( float* color )`n{`n", "void C_BaseEntity::GetColorModulation( float* color )`n{`n${t}extern bool GN_Native();`n${t}if ( GN_Native() && GetModel() && modelinfo->GetModelType( GetModel() ) == mod_studio )`n${t}{`n${t}${t}color[0] = color[1] = color[2] = 1;`n${t}${t}return;`n${t}}`n")
    # weapons can be taken through a fence
    , @('game\server\player.cpp', "${t}${t}if( pWeapon->FVisible( this, MASK_SOLID ) == false && ", "${t}${t}extern bool GN_Native();`n${t}${t}if( !GN_Native() && pWeapon->FVisible( this, MASK_SOLID ) == false && ")
    # its monsters think as often and as much when nobody sees them
    , @('game\server\ai_basenpc.cpp', "ConVar${t}ai_use_think_optimizations( `"ai_use_think_optimizations`", `"1`" );", "ConVar${t}ai_use_think_optimizations( `"ai_use_think_optimizations`", `"1`" );`nextern bool GN_Native();")
    , @('game\server\ai_basenpc.cpp', "( ai_use_think_optimizations.GetBool() &&", "( !GN_Native() && ai_use_think_optimizations.GetBool() &&")
    , @('game\server\ai_basenpc_schedule.cpp', "extern ConVar ai_use_think_optimizations;", "extern ConVar ai_use_think_optimizations;`nextern bool GN_Native();")
    , @('game\server\ai_basenpc_schedule.cpp', "( ai_use_think_optimizations.GetBool() &&", "( !GN_Native() && ai_use_think_optimizations.GetBool() &&")
    # they choose what to do while they stand around as in the original (gn_monster.cpp)
    , @('game\server\ai_basenpc.cpp', "void CAI_BaseNPC::RunAnimation( void )`n{", "bool GN_PickIdle( CAI_BaseNPC *npc, Activity activity, int &ideal );`nvoid CAI_BaseNPC::RunAnimation( void )`n{")
    , @('game\server\ai_basenpc.cpp', "${t}if ( m_NPCState != NPC_STATE_SCRIPT && m_NPCState != NPC_STATE_DEAD && m_Activity == ACT_IDLE && IsActivityFinished() )", "${t}if ( !GN_PickIdle( this, m_translatedActivity, m_nIdealSequence ) && m_NPCState != NPC_STATE_SCRIPT && m_NPCState != NPC_STATE_DEAD && m_Activity == ACT_IDLE && IsActivityFinished() )")
    # things to pick up fall as in the original (GN_Toss). A weapon falls as a point: that its box touches the shelf around it doesn't stop it
    , @('game\server\physics_main.cpp', "${t}PhysicsCheckVelocity();`n`n${t}if (trace.allsolid)`n${t}{${t}`n${t}${t}// entity is trapped in another solid`n${t}${t}// UNDONE: does this entity needs to be removed?`n${t}${t}SetAbsVelocity(vec3_origin);`n${t}${t}SetLocalAngularVelocity(vec3_angle);", "${t}PhysicsCheckVelocity();`n`n${t}extern bool GN_Native();`n${t}if (trace.allsolid && !GN_Native())`n${t}{${t}`n${t}${t}// entity is trapped in another solid`n${t}${t}// UNDONE: does this entity needs to be removed?`n${t}${t}SetAbsVelocity(vec3_origin);`n${t}${t}SetLocalAngularVelocity(vec3_angle);")
    # its water: what was a func_water counts as well, and there is no splash (gn_water.cpp)
    , @('game\shared\util_shared.h', "inline int UTIL_PointContents( const Vector &vec )`n{`n${t}return enginetrace->GetPointContents( vec );", "#ifndef CLIENT_DLL`nint GN_PointContents( const Vector &at );`n#endif`ninline int UTIL_PointContents( const Vector &vec )`n{`n#ifndef CLIENT_DLL`n${t}return enginetrace->GetPointContents( vec ) | GN_PointContents( vec );`n#endif`n${t}return enginetrace->GetPointContents( vec );")
    , @('game\shared\physics_main_shared.cpp', "#ifndef CLIENT_DLL`n$t$t${t}Splash();`n#endif // !CLIENT_DLL`n`n$t$t${t}// just crossed into water`n$t$t${t}EmitSound(", "#ifndef CLIENT_DLL`n$t$t${t}extern bool GN_Native();`n$t$t${t}extern bool GN_CrossWater( CBaseEntity *entity, bool in );`n$t$t${t}if ( !GN_CrossWater( this, true ) )`n$t$t$t${t}Splash();`n$t$t${t}if ( !GN_Native() )`n#endif // !CLIENT_DLL`n`n$t$t${t}// just crossed into water`n$t$t${t}EmitSound(")
    , @('game\shared\physics_main_shared.cpp', "$t$t${t}// just crossed out of water`n", "$t$t${t}// just crossed out of water`n#ifndef CLIENT_DLL`n$t$t${t}extern bool GN_CrossWater( CBaseEntity *entity, bool in );`n$t$t${t}if ( !GN_CrossWater( this, false ) )`n#endif`n")
    , @('game\shared\physics_main_shared.cpp', "${t}int cont = GetWaterType();`n`n${t}// We can exit", "${t}int cont = GetWaterType();`n#ifndef CLIENT_DLL`n${t}extern bool GN_FirstWater( CBaseEntity *entity );`n${t}if ( GN_FirstWater( this ) )`n$t${t}return;`n#endif`n`n${t}// We can exit")
    # the player's water, death and what goes on hurting him are the original's (gn_player.cpp)
    , @('game\server\player.h', "${t}void$t$t$t$t${t}WaterMove( void );", "${t}virtual void$t$t${t}WaterMove( void );")
    , @('game\server\player.h', "${t}void$t$t$t$t${t}CheckTimeBasedDamage( void );", "${t}virtual void$t$t${t}CheckTimeBasedDamage( void );")
    # and he can walk at once in a new game
    , @('game\server\player.cpp', "gpGlobals->eLoadType == MapLoad_NewGame && gpGlobals->curtime < 3.0 ) )`n${t}{`n$t${t}ucmd->forwardmove = 0;", "gpGlobals->eLoadType == MapLoad_NewGame && gpGlobals->curtime < 3.0 && !GN_Native() ) )`n${t}{`n$t${t}ucmd->forwardmove = 0;")
    , @('game\server\player.cpp', "void CBasePlayer::PlayerRunCommand(CUserCmd *ucmd, IMoveHelper *moveHelper)`n{", "extern bool GN_Native();`nvoid CBasePlayer::PlayerRunCommand(CUserCmd *ucmd, IMoveHelper *moveHelper)`n{")
    # subtitles: every sound of a native map (gn_message.cpp)
    , @('game\shared\SoundEmitterSystem.cpp', "$t$t${t}enginesound->EmitSound( `n$t$t$t${t}filter, `n$t$t$t${t}entindex, `n$t$t$t${t}ep.m_nChannel, ", "#ifndef CLIENT_DLL`n$t$t${t}GN_Heard( ep.m_pSoundName, entindex, ep.m_nChannel, ep.m_flVolume, ep.m_SoundLevel, ep.m_nFlags, ep.m_nPitch, ep.m_pOrigin );`n#endif`n$t$t${t}enginesound->EmitSound( `n$t$t$t${t}filter, `n$t$t$t${t}entindex, `n$t$t$t${t}ep.m_nChannel, ")
    , @('game\shared\SoundEmitterSystem.cpp', "$t$t${t}enginesound->StopSound( iEntIndex, iChannel, pSample );", "#ifndef CLIENT_DLL`n$t$t${t}GN_Heard( pSample, iEntIndex, iChannel, 0, 0, SND_STOP, 100, NULL );`n#endif`n$t$t${t}enginesound->StopSound( iEntIndex, iChannel, pSample );")
    , @('game\shared\SoundEmitterSystem.cpp', "$t$t${t}engine->EmitAmbientSound( entindex, origin, pSample, volume, soundlevel, flags, pitch, soundtime );", "$t$t${t}GN_Heard( pSample, entindex, CHAN_STATIC, volume, soundlevel, flags, pitch, &origin ); GN_LogSound( pSample, entindex, CHAN_STATIC, volume, soundlevel, flags, pitch, &origin );`n$t$t${t}engine->EmitAmbientSound( entindex, origin, pSample, volume, soundlevel, GN_SoundFlags( flags ), pitch, soundtime );")
    , @('game\shared\SoundEmitterSystem.cpp', "$t$t${t}engine->EmitAmbientSound( entindex, vecOrigin, name, vol, soundlevel, fFlags, pitch, soundtime );", "$t$t${t}GN_Heard( name, entindex, CHAN_STATIC, vol, soundlevel, fFlags, pitch, &vecOrigin ); GN_LogSound( name, entindex, CHAN_STATIC, vol, soundlevel, fFlags, pitch, &vecOrigin );`n$t$t${t}engine->EmitAmbientSound( entindex, vecOrigin, name, vol, soundlevel, GN_SoundFlags( fFlags ), pitch, soundtime );")
    , @('game\shared\SoundEmitterSystem.cpp', "// memdbgon must be the last include file in a .cpp file!!!", "extern bool GN_Native();`nstatic int GN_SoundFlags( int flags ) { return GN_Native() ? flags | SND_SHOULDPAUSE : flags; }`n#ifndef CLIENT_DLL`nvoid GN_Heard( const char *sample, int entity, int channel, float volume, int level, int flags, int pitch, const Vector *origin ); void GN_LogSound( const char *sample, int entity, int channel, float volume, int level, int flags, int pitch, const Vector *origin );`n#endif`n// memdbgon must be the last include file in a .cpp file!!!")
    , @('game\server\baseentity.cpp', "${t}CUtlVector< Vector > dummy;`n${t}enginesound->EmitSentenceByIndex(", "${t}CUtlVector< Vector > dummy;`n${t}extern void GN_Heard( const char *sample, int entity, int channel, float volume, int level, int flags, int pitch, const Vector *origin );`n${t}GN_Heard( UTIL_VarArgs( `"!%d`", iSentenceIndex ), iEntIndex, iChannel, flVolume, iSoundlevel, iFlags, iPitch, pOrigin );`n${t}enginesound->EmitSentenceByIndex(")
    # its light on models
    , @('game\client\c_func_conveyor.cpp', "IMPLEMENT_CLIENTCLASS_DT( C_FuncConveyor, DT_FuncConveyor, CFuncConveyor )", "float GN_ConveyorSpeed( C_BaseEntity *entity )`n{`n${t}C_FuncConveyor *conveyor = dynamic_cast<C_FuncConveyor *>( entity );`n${t}return conveyor ? conveyor->GetConveyorSpeed() : 0;`n}`n`nIMPLEMENT_CLIENTCLASS_DT( C_FuncConveyor, DT_FuncConveyor, CFuncConveyor )")
    # the original's muzzle flashes; the driver of the tank changes the level (gn_tank.cpp)
    , @('game\client\c_baseanimating.cpp', "void C_BaseAnimating::FireObsoleteEvent( const Vector& origin, const QAngle& angles, int event, const char *options )`n{", "extern bool GN_MuzzleEvent( C_BaseAnimating *model, int event, const char *options );`nvoid C_BaseAnimating::FireObsoleteEvent( const Vector& origin, const QAngle& angles, int event, const char *options )`n{`n${t}if ( GN_MuzzleEvent( this, event, options ) )`n${t}${t}return;")
    , @('game\server\triggers.cpp', "void CChangeLevel::TouchChangeLevel( CBaseEntity *pOther )`n{", "extern CBaseEntity *GN_TankOf( CBaseEntity *entity );`nvoid CChangeLevel::TouchChangeLevel( CBaseEntity *pOther )`n{")
    , @('game\server\triggers.cpp', "if ( !pPlayer->IsInAVehicle() && pPlayer->GetMoveType() == MOVETYPE_NOCLIP )", "if ( !pPlayer->IsInAVehicle() && !GN_TankOf( pPlayer ) && pPlayer->GetMoveType() == MOVETYPE_NOCLIP )")
    # null.mdl has no box: whoever has that model is a point, as in the original's engine
    , @('game\server\util.cpp', "$t${t}{`n$t$t${t}Error( `"%s: backwards mins/maxs`"", "$t${t}{`n$t$t${t}extern bool GN_Native();`n$t$t${t}if ( GN_Native() )`n$t$t$t${t}return;`n$t$t${t}Error( `"%s: backwards mins/maxs`"")
    # the sparks of its buttons, beams and lasers
    , @('game\server\EnvSpark.cpp', "bool bPlaySound, const Vector &vecDir )`n{`n", "bool bPlaySound, const Vector &vecDir )`n{`n${t}extern bool GN_Native();`n${t}extern void GN_DoSpark( CBaseEntity *entity, const Vector &at );`n${t}if ( GN_Native() )`n${t}{`n$t${t}GN_DoSpark( ent, location );`n$t${t}return;`n${t}}`n")
    , @('game\shared\beam_shared.cpp', "${t}if ( HasSpawnFlags(SF_BEAM_SPARKSTART|SF_BEAM_SPARKEND) )`n${t}{`n", "${t}extern bool GN_Native();`n${t}extern void GN_Sparks( const Vector &at );`n${t}if ( GN_Native() )`n${t}{`n$t${t}if ( HasSpawnFlags( SF_BEAM_SPARKSTART ) )`n$t$t${t}GN_Sparks( start );`n$t${t}if ( HasSpawnFlags( SF_BEAM_SPARKEND ) )`n$t$t${t}GN_Sparks( end );`n$t${t}return;`n${t}}`n${t}if ( HasSpawnFlags(SF_BEAM_SPARKSTART|SF_BEAM_SPARKEND) )`n${t}{`n")
    # its monsters' cries of pain
    , @('game\server\ai_basenpc.cpp', "${t}if ( !m_pSquad || !m_pSquad->SquadIsMember( info.GetAttacker() ) )`n${t}{`n${t}${t}PainSound( info );", "${t}extern bool GN_Moans( CAI_BaseNPC *npc, bool other );`n${t}if ( GN_Moans( this, !m_pSquad || !m_pSquad->SquadIsMember( info.GetAttacker() ) ) )`n${t}{`n${t}${t}PainSound( info );")
    # A player outside the trigger_transition can come back: the original looks again with every touch
    , @('game\server\triggers.cpp', "${t}if ( transitionState == TRANSITION_VOLUME_SCREENED_OUT )`n${t}{`n", "${t}if ( transitionState == TRANSITION_VOLUME_SCREENED_OUT )`n${t}{`n${t}${t}extern bool GN_Native();`n${t}${t}if ( GN_Native() )`n${t}${t}${t}m_bTouched = false;`n")
    # The original has no such check, and a landmark in a wall (west6d, west6e) sees everything there
    , @('game\server\triggers.cpp', "#ifndef HL1_DLL`n$t$t$t$t// HL1 works even with these errors!`n$t$t$t${t}return;`n#endif", "$t$t$t${t}extern bool GN_Native();`n$t$t$t${t}if ( !GN_Native() )`n$t$t$t$t${t}return;")
    , @('game\server\util.cpp', "$t${t}engine->GetPVSForCluster( clusterIndex, sizeof(pvs), pvs );`n${t}}`n`n${t}for ( CBaseEntity *pEntity = gEntList.NextEnt(pStartingEntity)", "$t${t}engine->GetPVSForCluster( clusterIndex, sizeof(pvs), pvs );`n$t${t}extern bool GN_Native();`n$t${t}if ( clusterIndex < 0 && GN_Native() )`n$t$t${t}V_memset( pvs, 0xFF, sizeof( pvs ) );`n${t}}`n`n${t}for ( CBaseEntity *pEntity = gEntList.NextEnt(pStartingEntity)")
    , @('game\client\c_baseanimating.cpp', "${t}if ( pState)`n${t}{`n${t}${t}modelrender->DrawModelExecute( *pState, *pInfo, pBoneToWorldArray );`n${t}}", "${t}if ( pState)`n${t}{`n${t}${t}extern bool GN_BeginModelLight( const Vector &origin );`n${t}${t}extern Vector GN_BodyMiddle( C_BaseAnimating *model );`n${t}${t}const bool lit = GN_BeginModelLight( GN_BodyMiddle( this ) );`n${t}${t}extern bool GN_Native();`n${t}${t}extern void GN_DrawShell( C_BaseAnimating *model, DrawModelState_t &state, ModelRenderInfo_t &info, matrix3x4_t *bones );`n${t}${t}const bool shell = m_nRenderFX == kRenderFxGlowShell && GN_Native();`n${t}${t}modelrender->DrawModelExecute( *pState, *pInfo, pBoneToWorldArray );`n${t}${t}if ( shell )`n${t}${t}${t}GN_DrawShell( this, *pState, *pInfo, pBoneToWorldArray );`n${t}${t}if ( lit )`n${t}${t}${t}modelrender->SuppressEngineLighting( false );`n${t}}")
    # bubbles, glowing sprites and shots into water as in the original
    , @('game\server\util.cpp', "void UTIL_Bubbles( const Vector& mins, const Vector& maxs, int count )`n{`n", "extern bool GN_ShowBubbles( const Vector &from, const Vector &to, int count, bool trail );`nvoid UTIL_Bubbles( const Vector& mins, const Vector& maxs, int count )`n{`n${t}if ( GN_ShowBubbles( mins, maxs, count, false ) )`n${t}${t}return;`n")
    , @('game\server\util.cpp', "void UTIL_BubbleTrail( const Vector& from, const Vector& to, int count )`n{`n", "void UTIL_BubbleTrail( const Vector& from, const Vector& to, int count )`n{`n${t}if ( GN_ShowBubbles( from, to, count, true ) )`n${t}${t}return;`n")
    , @('game\client\c_sprite.cpp', "float StandardGlowBlend( const pixelvis_queryparams_t &params, pixelvis_handle_t *queryHandle, int rendermode, int renderfx, int alpha, float *pscale )`n{`n${t}float dist;`n${t}float brightness;`n", "extern bool GN_GlowBlend( const Vector &at, int effect, int alpha, float *scale, float *blend );`nfloat StandardGlowBlend( const pixelvis_queryparams_t &params, pixelvis_handle_t *queryHandle, int rendermode, int renderfx, int alpha, float *pscale )`n{`n${t}float dist;`n${t}float brightness;`n${t}if ( GN_GlowBlend( params.position, renderfx, alpha, pscale, &brightness ) )`n${t}${t}return brightness;`n")
    # the original makes its network of paths without a word
    , @('game\server\ai_networkmanager.cpp', "${t}${t}${t}UTIL_CenterPrintAll( `"Node Graph out of Date. Rebuilding...\n`" );", "${t}${t}${t}extern bool GN_Native();`n${t}${t}${t}if ( !GN_Native() )`n${t}${t}${t}${t}UTIL_CenterPrintAll( `"Node Graph out of Date. Rebuilding...\n`" );")
    # its scripts and speakers: when they are over, who is put elsewhere, mouths; sounds have no scripts there
    , @('game\server\ai_basenpc_schedule.cpp', "${t}// Don't do this twice`n${t}MaintainActivity();", "${t}// Don't do this twice`n${t}extern bool GN_Native();`n${t}if ( GN_Native() && m_NPCState == NPC_STATE_SCRIPT && m_Activity == ACT_RESET && m_IdealActivity != ACT_RESET && m_iHealth > 0 && m_lifeState == LIFE_ALIVE && !GnScriptIdle() )`n${t}{${t}// a script is over; after an attack MaintainActivity plays it again at once, as the original does. MaintainSchedule of the original changes the animation at once, or his last pose is seen at the new place`n$t${t}SetIdealActivity( ACT_IDLE );`n$t${t}AdvanceToIdealActivity();`n${t}}`n${t}MaintainActivity();")
    # one that stops stands at once (RouteClear). Source lets it run on along what is left of its old way, even much later
    , @('game\server\ai_navigator.cpp', "bool CAI_Navigator::SetGoalFromStoppingPath()`n{`n", "bool CAI_Navigator::SetGoalFromStoppingPath()`n{`n${t}extern bool GN_Native();`n${t}if ( GN_Native() )`n${t}${t}return false;`n")
    # Move of the original comes one step after the walking animation, and goes as far as that has played: nothing in the first. Else he glides 0.2 s ahead
    , @('game\server\ai_navigator.cpp', "${t}SetActivity( GetMovementActivity() );`n`n${t}if ( m_bValidateActivitySpeed", "${t}SetActivity( GetMovementActivity() );`n`n${t}extern bool GN_Native();`n${t}if ( GN_Native() && GetActivity() != ACT_TRANSITION && ( GetActivity() != preMoveActivity || GetOuter()->GetCycle() == 0 ) )`n${t}{`n${t}${t}GetMotor()->SetMoveInterval( 0 );`n${t}${t}return AIMR_OK;`n${t}}`n`n${t}if ( m_bValidateActivitySpeed")
    # the original casts no shadows of models or doors: r_shadows is 0, hw.dll 100DADE8
    , @('game\client\c_baseanimating.cpp', "ShadowType_t C_BaseAnimating::ShadowCastType()`n{`n", "ShadowType_t C_BaseAnimating::ShadowCastType()`n{`n${t}extern bool GN_Native();`n${t}if ( GN_Native() )`n${t}${t}return SHADOWS_NONE;`n")
    , @('game\client\c_baseentity.cpp', "ShadowType_t C_BaseEntity::ShadowCastType()`n{`n", "ShadowType_t C_BaseEntity::ShadowCastType()`n{`n${t}extern bool GN_Native();`n${t}if ( GN_Native() )`n${t}${t}return SHADOWS_NONE;`n")
    # things to pick up: the original's boxes touch when they are 2 units apart, on every side (measured with the retail gunman.dll)
    , @('game\shared\collisionproperty.cpp', "${t}// Don't bloat below, we don't want to trigger it with our heads`n", "${t}extern bool GN_Native();`n${t}if ( GN_Native() && m_triggerBloat == 2 )`n${t}{`n${t}${t}*pVecWorldMins -= Vector( 2, 2, 2 );`n${t}${t}*pVecWorldMaxs += Vector( 2, 2, 2 );`n${t}${t}return;`n${t}}`n`n${t}// Don't bloat below, we don't want to trigger it with our heads`n")
    # bodies as ragdolls: gn_body.cpp
    , @('game\client\c_baseanimating.cpp', "${t}${t}${t}BuildTransformations( hdr, pos, q, parentTransform, bonesMaskNeedRecalc, boneComputed );`n", "${t}${t}${t}BuildTransformations( hdr, pos, q, parentTransform, bonesMaskNeedRecalc, boneComputed );`n${t}${t}${t}extern void GN_BodyBones( C_BaseAnimating *model, CStudioHdr *hdr, int mask );`n${t}${t}${t}GN_BodyBones( this, hdr, bonesMaskNeedRecalc );`n")
    , @('game\client\c_baseanimating.cpp', "void C_BaseAnimating::GetRenderBounds( Vector& theMins, Vector& theMaxs )`n{`n", "extern bool GN_BodyBounds( C_BaseAnimating *model, Vector &mins, Vector &maxs );`nvoid C_BaseAnimating::GetRenderBounds( Vector& theMins, Vector& theMaxs )`n{`n${t}if ( GN_BodyBounds( this, theMins, theMaxs ) )`n${t}${t}return;`n")
    , @('game\server\ai_basenpc.cpp', "$t$t${t}// teleport if it's a non-trivial distance`n", "$t$t${t}if ( GN_Native() )`n$t$t$t${t}IncrementInterpolationFrame();${t}// EF_NOINTERP, however far it is`n$t$t${t}// teleport if it's a non-trivial distance`n")
    , @('game\server\scripted.cpp', "${t}${t}float delay = m_flDelay + length + 0.1;`n", "${t}${t}extern bool GN_Native();`n${t}${t}float delay = GN_Native() ? m_flDelay : m_flDelay + length + 0.1;`n")
    , @('game\client\c_baseanimating.cpp', "${t}BaseClass::PostDataUpdate( updateType );`n`n${t}if ( m_bClientSideAnimation )", "${t}BaseClass::PostDataUpdate( updateType );`n`n${t}extern bool GN_Native();`n${t}if ( IsNoInterpolationFrame() && GN_Native() )`n${t}${t}m_SequenceTransitioner.RemoveAll();${t}// hw.dll 10073CB0: put elsewhere, he does not fade from his old pose. By the next picture Source may have forgotten it`n`n${t}if ( m_bClientSideAnimation )")
    , @('game\client\c_baseanimating.cpp', "${t}${t}float value = GetMouth()->mouthopen / 64.0;`n", "${t}${t}extern bool GN_Native();`n${t}${t}extern float GM_MouthOpen( int entity );`n${t}${t}float value = GN_Native() ? GM_MouthOpen( entindex() ) : GetMouth()->mouthopen / 64.0;${t}// gm_mouth.cpp`n")
    , @('game\server\ai_basenpc.h', "${t}virtual void$t${t}SetActivity( Activity NewActivity );", "${t}virtual void$t${t}SetActivity( Activity NewActivity );`n${t}bool$t$t$t${t}GnScriptIdle();${t}// gn_script.cpp")
    , @('game\server\ai_basenpc.cpp', "${t}if (m_Activity == NewActivity)`n${t}{`n$t${t}return;`n${t}}`n`n${t}// Don't do this if I'm playing a transition, unless it's ACT_RESET.", "${t}if (m_Activity == NewActivity)`n${t}{`n$t${t}return;`n${t}}`n${t}if ( NewActivity != ACT_RESET && GnScriptIdle() )`n$t${t}return;`n`n${t}// Don't do this if I'm playing a transition, unless it's ACT_RESET.")
    # The mouth opens before the bones are placed: the value of the server, which is always 0, comes back with every update and would be shown
    , @('game\client\c_baseanimating.cpp', "$t$t${t}StandardBlendingRules( hdr, pos, q, currentTime, bonesMaskNeedRecalc );`n`n$t$t${t}CBoneBitList boneComputed;", "$t$t${t}extern bool GN_Native();`n$t$t${t}if ( GN_Native() )`n$t$t$t${t}ControlMouth( hdr );`n$t$t${t}StandardBlendingRules( hdr, pos, q, currentTime, bonesMaskNeedRecalc );`n`n$t$t${t}CBoneBitList boneComputed;")
    , @('game\client\c_baseanimating.cpp', "${t}if ( !MouthInfo().NeedsEnvelope() )`n$t${t}return;`n`n${t}if ( !pstudiohdr )", "${t}extern bool GN_Native();`n${t}if ( !GN_Native() && !MouthInfo().NeedsEnvelope() )`n$t${t}return;`n`n${t}if ( !pstudiohdr )")
    # its doors: one that does not wait to be used again (32) is deaf while it is open (CBaseDoor::Use, doors.cpp:519). Source has those that begin open the other way round
    , @('game\server\doors.cpp', "${t}if (m_bLocked)`n$t${t}return; `n`n${t}if (m_toggle_state == TS_AT_BOTTOM)`n${t}{${t}`n$t${t}DoorGoUp();", "${t}if (m_bLocked)`n$t${t}return; `n`n${t}extern bool GN_Native();`n${t}const bool swapped = !IsRotatingDoor() && ( m_eSpawnPosition == FUNC_DOOR_SPAWN_OPEN || HasSpawnFlags( SF_DOOR_START_OPEN_OBSOLETE ) );`n${t}if ( GN_Native() && !HasSpawnFlags( SF_DOOR_NO_AUTO_RETURN ) && m_toggle_state == ( swapped ? TS_AT_BOTTOM : TS_AT_TOP ) )`n$t${t}return;`n`n${t}if (m_toggle_state == TS_AT_BOTTOM)`n${t}{${t}`n$t${t}DoorGoUp();")
    , @('game\shared\SoundEmitterSystem.cpp', "${t}if ( IsPC() && !g_bPermitDirectSoundPrecache )", "${t}if ( IsPC() && !g_bPermitDirectSoundPrecache && false )${t}// the original's sounds have no scripts")
    # its boxes: how much they take of what
    , @('game\server\props.cpp', "${t}int iDmgType = inputInfo.GetDamageType();`n`n${t}// Bullet damage?", "${t}int iDmgType = inputInfo.GetDamageType();`n`n${t}extern bool GN_Native();`n${t}if ( GN_Native() )${t}${t}// CBreakable::TakeDamage of the original`n${t}${t}return flDamage * ( iDmgType & DMG_CLUB ? 2 : 1 ) * ( iDmgType & DMG_POISON ? 0.1f : 1 );`n`n${t}// Bullet damage?")
    # its walls that come and go: something can switch them only on or only off
    , @('game\server\bmodels.cpp', "${t}void	InputToggle( inputdata_t &inputdata );`n`n${t}void	TurnOff( void );", "${t}void	InputToggle( inputdata_t &inputdata );`n${t}void	InputTurnOn( inputdata_t & ) { TurnOn(); }`n${t}void	InputTurnOff( inputdata_t & ) { TurnOff(); }`n`n${t}void	TurnOff( void );")
    , @('game\server\bmodels.cpp', "${t}DEFINE_INPUTFUNC( FIELD_VOID, `"Toggle`", InputToggle ),`n`nEND_DATADESC()`n`n`nLINK_ENTITY_TO_CLASS( func_wall_toggle,", "${t}DEFINE_INPUTFUNC( FIELD_VOID, `"Toggle`", InputToggle ),`n${t}DEFINE_INPUTFUNC( FIELD_VOID, `"TurnOn`", InputTurnOn ),`n${t}DEFINE_INPUTFUNC( FIELD_VOID, `"TurnOff`", InputTurnOff ),`n`nEND_DATADESC()`n`n`nLINK_ENTITY_TO_CLASS( func_wall_toggle,")
    , @('game\server\bmodels.cpp', "USE_TYPE useType, float value );`n`n${t}int${t}${t}m_nState;", "USE_TYPE useType, float value );`n${t}void${t}InputFrame( inputdata_t & ) { SetTextureFrameIndex( m_nState = 1 - m_nState ); }`n`n${t}int${t}${t}m_nState;")   # func_wall: a use shows the other pictures of its textures
    , @('game\server\bmodels.cpp', "${t}DEFINE_FIELD( m_nState,${t}FIELD_INTEGER ),`n", "${t}DEFINE_FIELD( m_nState,${t}FIELD_INTEGER ),`n${t}DEFINE_INPUTFUNC( FIELD_VOID, `"Toggle`", InputFrame ),`n")
    # its sentences (attenuation 2, 1.25, .8 and none), its buttons' sounds and what lies in its boxes
    , @('game\server\scripted.cpp', "${t}m_TempAttenuation = 0;`n", "${t}extern bool GN_Native();`n${t}static const soundlevel_t gmlevels[] = { SNDLVL_60dB, (soundlevel_t)66, SNDLVL_75dB, SNDLVL_NONE };`n${t}if ( GN_Native() )`n$t${t}m_iSoundLevel = gmlevels[clamp( m_TempAttenuation, 0, 3 )];`n${t}m_TempAttenuation = 0;`n")
    , @('game\server\buttons.cpp', "string_t MakeButtonSound( int sound )`n{ `n", "string_t MakeButtonSound( int sound )`n{ `n${t}extern bool GN_Native();`n${t}extern const char *GN_ButtonSound( int );`n${t}if ( GN_Native() )`n$t${t}return MAKE_STRING( GN_ButtonSound( sound ) );`n")
    , @('game\server\func_break.cpp', "${t}else if (FStrEq(szKeyName, `"spawnobject`") )`n", "${t}else if (FStrEq(szKeyName, `"gunman_spawnobject`") )`n$t${t}m_iszSpawnObject = AllocPooledString( szValue );`n${t}else if (FStrEq(szKeyName, `"spawnobject`") )`n")
    # its mounted guns: the use key within reach is enough to take one, and he keeps it while he stays within 30 units of where he took it
    # (func_tank.cpp:341 to 445 of the original). They turn as he looks, not to what he looks at (func_tank.cpp:521), and make no sound when taken
    , @('game\server\hl2\func_tank.cpp', "${t}if ( m_hControlVolume->IsTouching( pTest ) )`n$t${t}return true;", "${t}extern bool GN_Native();`n${t}if ( GN_Native() ? ( m_vecControllerUsePos - pTest->GetLocalOrigin() ).Length() < 30 : m_hControlVolume->IsTouching( pTest ) )`n$t${t}return true;")
    , @('game\server\hl2\func_tank.cpp', "$t${t}if ( !m_hControlVolume->IsTouching( pPlayer ) )`n$t$t${t}return;", "$t${t}extern bool GN_Native();`n$t${t}if ( !GN_Native() && !m_hControlVolume->IsTouching( pPlayer ) )`n$t$t${t}return;")
    , @('game\server\hl2\func_tank.cpp', "${t}Vector vecTarget;`n${t}CalcPlayerCrosshairTarget( &vecTarget );`n", "${t}extern bool GN_Native();`n${t}if ( GN_Native() && ToBasePlayer( GetController() ) )`n${t}{`n$t${t}*pAngles = ToBasePlayer( GetController() )->pl.v_angle;`n$t${t}return;`n${t}}`n${t}Vector vecTarget;`n${t}CalcPlayerCrosshairTarget( &vecTarget );`n")
    , @('game\server\hl2\func_tank.cpp', "${t}EmitSound( `"Func_Tank.BeginUse`" );", "${t}extern bool GN_Native();`n${t}if ( !GN_Native() )`n$t${t}EmitSound( `"Func_Tank.BeginUse`" );")
    # a map without path points needs no graph: Source would switch all monsters off after a level change into one
    , @('game\server\ai_saverestore.cpp', "g_pBigAINet->NumNodes() == 0 && !g_pAINetworkManager->NetworksLoaded() )", "g_pBigAINet->NumNodes() == 0 && !g_pAINetworkManager->NetworksLoaded() && !( GN_Native() && !Q_strstr( engine->GetMapEntitiesString(), `"\`"info_node`" ) ) )")
    , @('game\server\ai_saverestore.cpp', "// memdbgon must be the last include file in a .cpp file!!!", "extern bool GN_Native();`n// memdbgon must be the last include file in a .cpp file!!!")
    # a name that entities of different kinds share: each kind gets only its own input (gn_level.cpp, native_map.py)
    , @('game\server\baseentity.h', "${t}void InputUse( inputdata_t &inputdata );", "${t}void InputUse( inputdata_t &inputdata );`n${t}void InputGunman( inputdata_t &inputdata );${t}// gn_level.cpp")
    , @('game\server\baseentity.cpp', "${t}DEFINE_INPUTFUNC( FIELD_VOID, `"Use`", InputUse ),", "${t}DEFINE_INPUTFUNC( FIELD_VOID, `"Use`", InputUse ),`n${t}DEFINE_INPUTFUNC( FIELD_STRING, `"GunmanInput`", InputGunman ),")
    # studio_render.cpp: rotations between two frames and between two poses; Source's shortcut is up to 1.7 units off (MODEL_PORTING.md)
    , @('public\bone_setup.cpp', 'QuaternionBlend( q1, q2, s, q );', 'QuaternionSlerp( q1, q2, s, q );')
    , @('public\bone_setup.cpp', 'QuaternionBlend( q2[i], q1[i], s1, q3 );', 'QuaternionSlerp( q2[i], q1[i], s1, q3 );')
)
# Always start from Valve's own text, so that a change that is gone from the list above is gone from the build too.
# In src/public only the file named here: build_sdk.ps1 has its own changes there.
$enc = [Text.Encoding]::Latin1
$files = @('public/bone_setup.cpp') + @($changes | ForEach-Object { $_[0].Replace('\', '/') }) +
    @(git -C $Sdk diff --name-only HEAD -- src/game 2>$null | Where-Object { $_ -like '*.cpp' -or $_ -like '*.h' } | ForEach-Object { $_.Substring(4) }) | Sort-Object -Unique
$temp = New-TemporaryFile
foreach ($name in $files) {
    cmd /c "git -C `"$Sdk`" show `"HEAD:src/$name`" > `"$temp`""
    if ($LASTEXITCODE) { throw "cannot read the original $name" }
    $text = [IO.File]::ReadAllText($temp, $enc).Replace("`r`n", "`n")
    foreach ($c in $changes) {
        if ($c[0].Replace('\', '/') -ne $name) { continue }
        if (-not $text.Contains($c[1])) { throw "$name does not contain: $($c[1])" }
        $text = $text.Replace($c[1], $c[2])
    }
    if ([IO.File]::ReadAllText("$src\$name", $enc) -cne $text) { [IO.File]::WriteAllText("$src\$name", $text, $enc) }
}
Remove-Item $temp

# x87 math, like the original; the SDK compiles everything as C++ unless told otherwise
$plain = "`n$t$t$t{`n$t$t$t$t`$Configuration`n$t$t$t$t{`n$t$t$t$t$t`$Compiler`n$t$t$t$t$t{`n$t$t$t$t$t$t`$Create/UsePrecompiledHeader $t`"Not Using Precompiled Headers`"`n$t$t$t$t$t$t`$AdditionalOptions $t`"/arch:IA32`"`n$t$t$t$t$t}`n$t$t$t$t}`n$t$t$t}"
$shared = "$t$t$t`$File$t`"`$SRCDIR\game\shared\gunman"
$lists = @{
    server = @("$shared\gm_hull.cpp`"$plain", "$shared\gm_pmhost.cpp`"$plain", "$shared\original\pm_math.c`"$($plain.Replace('/arch:IA32', '/arch:IA32 /TC'))") +
        ('client', 'engine', 'linkserver', 'physics', 'save', 'services', 'studio', 'world' | ForEach-Object { "$t$t$t`$File$t`"gunman\goldsrc\gm_$_.cpp`"$plain" }) +
        ('host', 'proxy', 'model', 'sprite', 'caption' | ForEach-Object { "$t$t$t`$File$t`"gunman\gm_$_.cpp`"" })
    client = @("$shared\gm_hull.cpp`"$plain", "$t$t$t`$File$t`"gunman\gm_light.cpp`"$plain") +
        ('view', 'materials', 'model', 'sprite' | ForEach-Object { "$t$t$t`$File$t`"gunman\gm_$_.cpp`"" })
}
$lists.server += "$t$t$t`$File$t`"gunman\goldsrc\gm_hudstate.cpp`"$plain"
$lists.server += "$t$t$t`$File$t`"gunman\gm_message.cpp`""
$lists.client += "$t$t$t`$File$t`"gunman\goldsrc\gm_menu.cpp`"$plain"
$lists.client += 'effects', 'mouth', 'hud', 'hud_draw', 'music', 'menu_panel', 'ragdoll', 'loading', 'subtitles' | ForEach-Object { "$t$t$t`$File$t`"gunman\gm_$_.cpp`"" }
foreach ($side in 'server', 'client') { $lists.$side += "$shared\native\gn_native.cpp`""; $lists.$side += "$shared\native\gn_soundlog.cpp`"" }
$lists.server += 'script', 'break', 'tables', 'level', 'movement', 'water', 'player', 'entities', 'logic', 'train', 'gauss', 'monster', 'bandit', 'demoman', 'scorpion', 'raptor', 'cricket', 'chopper', 'sentry', 'tank', 'flyers', 'scenery', 'bullet', 'unarmed', 'pushable', 'explosive', 'weapon', 'hud', 'dml', 'dmlgrenade', 'shotgun', 'minigun', 'fists', 'beamgun', 'chemgun', 'message', 'decore', 'meteor', 'hologram', 'talk', 'scientist', 'hunter', 'critter', 'tube', 'rust', 'gunner', 'endboss', 'fish', 'test' | ForEach-Object { "$t$t$t`$File$t`"gunman\native\gn_$_.cpp`"" }
$lists.client += 'effects', 'water', 'listen', 'body' | ForEach-Object { "$t$t$t`$File$t`"gunman\native\gn_$_.cpp`"" }
$regenerate = $false
foreach ($side in 'server', 'client') {
    $f = "$src\game\$side\${side}_hl2.vpc"
    $text = [IO.File]::ReadAllText($f)
    $clean = [regex]::Replace($text, '(?s)\r?\n[^\n]*// Gunman begin.*?// Gunman end', '')
    $list = $lists[$side] -join "`n"
    $line = "`"`$SRCDIR\game\shared\hl2\hl_gamemovement.h`""
    if (-not $clean.Contains($line)) { throw "$f does not look as expected" }
    $new = $clean.Replace($line, "$line`n$t$t$t// Gunman begin`n$list`n$t$t$t// Gunman end")
    if ($new -ne $text) { [IO.File]::WriteAllText($f, $new); $regenerate = $true }
}
if ($regenerate) {
    Push-Location $src
    try { .\devtools\bin\vpc.exe /hl2 +game /mksln games.sln /2013 | Out-Null } finally { Pop-Location }
    foreach ($p in 'client\client_hl2', 'server\server_hl2') {
        $f = "$src\game\$p.vcxproj"
        [IO.File]::WriteAllText($f, [IO.File]::ReadAllText($f).Replace('$(VCInstallDir)bin\ml.exe', '$(VCToolsInstallDir)bin\Hostx64\x86\ml.exe'))
    }
}

$vswhere = "${env:ProgramFiles(x86)}\Microsoft Visual Studio\Installer\vswhere.exe"
$msbuild = & $vswhere -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -latest -find MSBuild\Current\Bin\MSBuild.exe | Select-Object -First 1
if (-not $msbuild) { throw 'No Visual Studio C++ tools found' }
$env:_CL_ = "/WX- /Zc:strictStrings- /Zc:threadSafeInit- /Zc:sizedDealloc- /MP$([Math]::Max(1, $Jobs / 2)) /I`"$repo\tools\sdk_spike\compat`""
# Sources that are gone from this repository
foreach ($f in 'server\gunman\gm_func_ladder', 'server\gunman\gm_movetest', 'shared\gunman\gm_gamemovement', 'shared\gunman\original\pm_shared') {
    Remove-Item "$src\game\$f.cpp", "$src\game\$f.h", "$src\game\$f.c" -ErrorAction Ignore -Exclude pm_shared.h
}
$logs = New-Item -ItemType Directory -Force "$Sdk\build_logs"
# Both at once; each takes the environment it is started with.
$builds = foreach ($side in 'server', 'client') {
    $env:_LINK_ = 'legacy_stdio_definitions.lib /SAFESEH:NO /WX:NO'
    if ($side -eq 'client') { $env:_LINK_ += ' /FORCE:MULTIPLE' }        # see build_sdk.ps1
    $log = "$logs\gunman_$side.log"
    $process = Start-Process $msbuild -NoNewWindow -PassThru -RedirectStandardOutput $log -ArgumentList "`"$src\game\$side\${side}_hl2.vcxproj`"",
        '/p:Configuration=Release', '/p:Platform=Win32', '/p:PlatformToolset=v145', '/p:WindowsTargetPlatformVersion=10.0', '/p:PreferredToolArchitecture=x64', '/nologo', '/v:m', '/nr:false'
    $null = $process.Handle                                              # or its exit code is lost
    @{ side = $side; log = $log; process = $process }
}
foreach ($build in $builds) {
    $build.process.WaitForExit()
    $side = $build.side
    if ($build.process.ExitCode) { Select-String $build.log -Pattern 'error [A-Z]+\d+' | ForEach-Object Line | Sort-Object -Unique | Select-Object -First 25; $failed = $true; continue }
    $bad = Select-String $build.log -Pattern 'LNK(4006|2001|2019)' | Where-Object Line -notmatch '_hypot'
    if ($bad) { throw "Unexpected linker conflict: $($bad[0].Line)" }
    "built $side"
    if ($Out) { Copy-Item "$Sdk\game\mod_hl2\bin\$side.dll" $Out -Force }
}
if ($failed) { throw "see the logs in $logs" }
$env:GUNMAN_ORIGINAL = $original
# Always: both only compile what is new, and an old file must not be installed
if (-not $SkipLogic) {
    python -I "$repo\tools\logic\build_logic.py"
    if ($LASTEXITCODE) { throw 'gunman_logic.dll was not built' }
    if ($Out) { Copy-Item "$repo\build\gunman_logic.dll" $Out -Force; "copied to $Out" }
}
# The original client and its engine side; vgui.dll comes with tools/convert/copy_data.py
python -I "$repo\tools\client\build_client.py"
if ($LASTEXITCODE) { throw 'the client was not built' }
if ($Out) { Copy-Item "$repo\build\gunman_client.dll", "$repo\build\gunman_clientengine.dll" $Out -Force }
# The window before the game lies next to gameinfo.txt
if ($Out -and -not $SkipLogic) { & "$repo\tools\launcher\build.ps1" -Out (Split-Path $Out); Copy-Item "$repo\play.bat" (Split-Path $Out) -Force }
