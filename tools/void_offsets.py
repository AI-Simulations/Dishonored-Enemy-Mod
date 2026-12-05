"""Writes void/offsets.inc from build/d2_types.txt and build/do_types.txt: the member offsets the mod uses, for both games.
Add a "Class.member" line to WANT and run again. A member missing in a game gets -1 and the code that needs it stays off."""
import os, sys
ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
WANT = """
idGameLocal.m_managedObjectContainer idGameLocal.m_factionManager idGameLocal.m_spawnedEntityList idGameLocal.m_gamestate
arkCpntNavigation.m_inProgressNavigationHandle arkCpntNavigation.m_inProgressNavigationData arkCpntNavigation.m_lastValidPosition arkCpntNavigation.m_speedTable arkCpntNavigation.m_navigationReqMgr arkCpntNavigation.m_desiredVelocityForSteering arkCpntNavigation.m_locomotionReqHandle arkCpntNavigation.m_locoAnimReqHandle arkCpntNavigation.m_character arkNavigationRequestData.m_speedIdx arkNavigationRequestData.m_speedMps
arkGameflowManager.m_notifierNodes arkGameflowNodeBase.m_state arkGameflowNodeBase.m_nodeName arkGameflowNodeTask.m_targetsToMark arkGameflowNodeTask.m_optional arkGameflowNodeNotifier.m_notificationState
idGameLocal.m_mapFileName idGameLocal.m_timeManager idGameLocal.m_gameLogic idGameLocal.m_gameflowManager idGameLocal.m_difficultyManager idGameLocal.m_factionManagerDLC
arkFactionManagerDLC.m_factionRelationshipTable arkFactionManagerDLC.m_declFactionList
idEntity.name idEntity.entityDef idEntity.m_components idEntity.m_componentTypeNums idEntity.flags idEntity.m_spawnId idEntity.thinkFlags
arkCpntHealth.m_health arkCpntHealth.m_infiniteHealth arkCpntHealth.m_ignoredDamageTypes arkCpntHealth.m_ignoredDamageEnd
arkCpntFaction.m_factionIdx arkCpntFaction.m_currentFactionName
arkFactionManager.m_factionsRelationShip arkFactionManager.m_declList arkFactionManager.m_entityRelationship
arkFactionRelationShip_t.m_relationship arkFactionRelationShip_t.m_initialRelationship arkFactionRelationShip_t.m_declFaction arkFactionRelationShip_t.m_entity
arkDeclCpntFaction.m_factionName arkDeclCpntFaction.m_defaultRelationship
arkMenuOptionSetting.m_label arkMenuOptionSetting.m_runtimeLabel arkMenuOptionSetting.m_description arkMenuOptionSetting.m_categoryIndex
arkMenuOptionSetting.m_widget arkMenuOptionSetting.m_runtimeSetting arkMenuOptionSetting.m_platform arkMenuOptionSetting.m_availability
arkMenuOptionWidget.m_type arkMenuOptionWidget.m_selectedValue arkMenuOptionWidget.m_minimum arkMenuOptionWidget.m_maximum arkMenuOptionWidget.m_interval
arkMenuOptionWidget.m_stringValues arkMenuOptionWidget.m_runtimeStringValues arkMenuOptionWidget.m_locked arkMenuOptionWidget.m_displayValue
arkMenuSectionOption.m_decl arkMenuSectionOption.m_cachedIggyFile arkMenuSectionOption.m_cachedFlashObjects arkMenuSectionOption.m_optionType
arkDeclMenuSectionOption.m_categories arkDeclMenuSectionOptionGameplay.m_settings
arkPlayer.m_character arkPlayer.m_cpntPowers arkPlayer.m_attributeCpnt
idEntity.m_currentReferenceFrame idEntity.spawnPosition idEntity.spawnOrientation idEntity.m_spawnerEntity idEntity.m_worldSection idEntity.m_savegameFlags
arkCpntHealthEvolved.m_cannotLoseHealth arkCpntMana.m_mana arkCpntMana.m_attributes arkCpntMana.m_maxAttributeIndex
arkCpntInventory.m_items arkCpntInventory.m_cannotLoseAmmo arkCpntInventory.m_coins
arkInventoryItem.m_decl arkInventoryItem.m_quantity arkInventoryItem.m_maxQuantity
arkCpntPlayerCamera.m_pitch arkCpntPlayerCamera.m_yaw arkCpntPlayerController.m_inputMoveCmd arkCpntPlayerPhysics.m_disableGravityStrengthCount
idEntity.renderModelInfo idGameLocal.m_gameTimeManager
idEntity.m_componentDecls idEntity.m_actualLODLevel arkNPC.m_defaultComponentDeclCount arkSpawner.m_NPCType arkSpawner.m_npcVariation arkSpawner.m_useDeadEntityDef
arkNpcVariation_t.m_headSkin arkNpcVariation_t.m_entityName arkCpntSpawner.m_spawnedEntities arkCpntSpawner.m_preSpawnedEntities arkCpntSpawner.m_lastError
arkCpntSpawner.m_activationParams arkMsgActivate.m_spawnOrigin arkDeclCpntSpawner.m_entityDef arkDeclCpntSpawner.m_addNPCInTotalStat
arkCpntAttributes.m_attributes arkCpntDoppelganger.m_timer arkCpntDoppelganger.m_duration arkCpntDoppelgangerNpc.m_despawnTimer arkCpntDoppelgangerNpc.m_state
arkGameLogicStateInGame.m_entityMarkerManager arkEntityMarkerManager.m_markers arkEntityMarker.m_target arkEntityMarker.m_targetSpawnedId arkEntityMarker.m_attachedTargetPosition
arkEntityMarker.m_markerOrigin arkEntityMarker.m_isRemoved arkEntityMarker.m_isHiding arkEntityMarkerObjective.m_cachedOptional arkCpntWallOfLight.m_powered
arkCpntDoppelganger.m_stateMachine arkCpntDoppelganger.m_fastMoveTimer arkCpntDoppelganger.m_navigationCpnt arkCpntHealthEvolved.m_currentHealthType arkCpntHealth.m_attackerResponsibleForIncapacitated arkCpntPlayerChaos.m_currentChaosLevel arkCpntPlayerChaos.m_currentChaosPoints
arkCpntAIKnowledge.m_blackboard arkBlackboard_Knowledge.m_attentionTargets arkRecordKd_AttentionTarget.m_perceivedRelationship arkRecordKd_AttentionTarget.m_cachedRelationship
arkGameLogicManager.m_states arkGameLogicManager.m_stateStack arkCpntPlayerController.m_cinematicController arkPlayerCinematicController.m_state arkPlayerCinematicController.m_controlsLocked
""".split()
SIZES = "arkMenuOptionSetting arkMenuOptionWidget arkFactionRelationShip_t idEntity arkPlayer arkInventoryItem arkRecordKd_AttentionTarget".split()
def load(path):
    cls = {}; cur = None
    for l in open(path):
        if l.startswith('class '): p = l.split(); cur = cls[p[1]] = {'': int(p[-1], 16)}
        elif cur is not None and l.startswith('  +'): p = l.split(); cur[p[-1]] = int(p[0][1:], 16)
    return cls
def main():
    d2 = load(os.path.join(ROOT, 'build', 'd2_types.txt')); do = load(os.path.join(ROOT, 'build', 'do_types.txt')); out = ['// Generated by tools/void_offsets.py from the engine type tables. X(name, Dishonored 2, Death of the Outsider)']
    def get(t, c, m): v = t.get(c, {}).get(m); return '-1' if v is None or v > 0x7fffffff else hex(v)
    for w in WANT: c, m = w.split('.'); out.append('X(%s_%s, %s, %s)' % (c, m, get(d2, c, m), get(do, c, m)))
    for c in SIZES: out.append('X(sizeof_%s, %s, %s)' % (c, get(d2, c, ''), get(do, c, '')))
    open(os.path.join(ROOT, 'void', 'offsets.inc'), 'w').write('\n'.join(out) + '\n'); print(len(out) - 1, 'offsets')
if __name__ == '__main__': main()
