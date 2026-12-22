/*
 * This file is part of mod-riding-speed, released under the MIT license.
 *
 * Cataclysm-style mount speed: the riding skill decides how fast a mount is,
 * not the mount itself.
 */

#include "ConfigValueCache.h"
#include "Player.h"
#include "ScriptMgr.h"
#include "SpellAuraEffects.h"
#include "SpellAuras.h"
#include "SpellInfo.h"
#include "SpellMgr.h"
#include <unordered_set>
#include <vector>

namespace
{
    enum class RidingSpeedConfig
    {
        ENABLED,
        SCRIPTED_MOUNTS_GRANT_310,

        NUM_CONFIGS
    };

    class RidingSpeedConfigData : public ConfigValueCache<RidingSpeedConfig>
    {
    public:
        RidingSpeedConfigData() : ConfigValueCache(RidingSpeedConfig::NUM_CONFIGS) { }

        void BuildConfigCache() override
        {
            SetConfigValue<bool>(RidingSpeedConfig::ENABLED, "RidingSpeed.Enable", true);
            SetConfigValue<bool>(RidingSpeedConfig::SCRIPTED_MOUNTS_GRANT_310,
                "RidingSpeed.ScriptedMountsGrant310", true);
        }
    };

    RidingSpeedConfigData ridingSpeedConfig;

    // Values of the riding skill (SKILL_RIDING) for each rank
    constexpr uint16 SKILL_APPRENTICE = 75;
    constexpr uint16 SKILL_JOURNEYMAN = 150;
    constexpr uint16 SKILL_EXPERT     = 225;
    constexpr uint16 SKILL_ARTISAN    = 300;

    // Spells cast by the core's spell_gen_mount script. They carry the speed auras
    // but are not part of the Mounts skill line. Keep in sync with spell_generic.cpp.
    std::unordered_set<uint32> const ScriptedMountSpells =
    {
        42680, 42683, 42667, 42668,         // Magic Broom
        51621, 48024, 51617, 48023,         // Headless Horseman's Mount
        54726, 54727,                       // Winged Steed of the Ebon Blade
        58997, 58999,                       // Big Blizzard Bear
        71344, 71345, 71346, 71347,         // Big Love Rocket
        72281, 72282, 72283, 72284,         // Invincible
        74854, 74855,                       // Blazing Hippogryph
        75619, 75620, 75617, 75618, 76153,  // Celestial Steed
        75957, 75972, 76154                 // X-53 Touring Rocket
    };

    // Mounts which reach 310% through their script, without setting the core's 310% flag
    std::unordered_set<uint32> const Scripted310MountSpells =
    {
        72286, // Invincible
        71342  // Big Love Rocket
    };

    // A mount from the player's collection, as opposed to quest, loaner or vehicle mounts
    bool IsAffectedMount(SpellInfo const* spellInfo)
    {
        if (!spellInfo->HasAura(SPELL_AURA_MOUNTED))
            return false;

        if (ScriptedMountSpells.count(spellInfo->Id))
            return true;

        SkillLineAbilityMapBounds bounds = sSpellMgr->GetSkillLineAbilityMapBounds(spellInfo->Id);
        for (auto itr = bounds.first; itr != bounds.second; ++itr)
            if (itr->second->SkillLine == SKILL_MOUNTS)
                return true;

        return false;
    }

    bool Has310Mount(Player* player)
    {
        if (player->Has310Flyer(false))
            return true;

        if (ridingSpeedConfig.GetConfigValue<bool>(RidingSpeedConfig::SCRIPTED_MOUNTS_GRANT_310))
            for (uint32 spellId : Scripted310MountSpells)
                if (player->HasSpell(spellId))
                    return true;

        return false;
    }

    int32 GetMountSpeed(Player* player, AuraEffect const* effect)
    {
        int32 const nativeSpeed = effect->GetSpellInfo()->Effects[effect->GetEffIndex()].CalcValue();
        uint16 const skill = player->GetBaseSkillValue(SKILL_RIDING);

        if (effect->GetAuraType() == SPELL_AURA_MOD_INCREASE_MOUNTED_SPEED)
        {
            if (skill >= SKILL_JOURNEYMAN)
                return 100;

            if (skill >= SKILL_APPRENTICE)
                return 60;
        }
        else if (effect->GetAuraType() == SPELL_AURA_MOD_INCREASE_MOUNTED_FLIGHT_SPEED)
        {
            if (skill >= SKILL_ARTISAN)
            {
                if (Has310Mount(player))
                    return 310;

                return 280;
            }

            if (skill >= SKILL_EXPERT)
                return 150;
        }

        return nativeSpeed;
    }

    void ApplyRidingSpeed(Player* player, AuraEffect* effect)
    {
        AuraType const type = effect->GetAuraType();
        if (type != SPELL_AURA_MOD_INCREASE_MOUNTED_SPEED && type != SPELL_AURA_MOD_INCREASE_MOUNTED_FLIGHT_SPEED)
            return;

        // Updates the movement speed and stops the core from recalculating the amount
        effect->ChangeAmount(GetMountSpeed(player, effect));
    }

    // Re-evaluate the mount the player is currently riding
    void RefreshRidingSpeed(Player* player)
    {
        for (AuraType type : { SPELL_AURA_MOD_INCREASE_MOUNTED_SPEED, SPELL_AURA_MOD_INCREASE_MOUNTED_FLIGHT_SPEED })
        {
            // Copy the list: ChangeAmount() removes and re-adds the effect in it
            Unit::AuraEffectList const& list = player->GetAuraEffectsByType(type);
            std::vector<AuraEffect*> const effects(list.begin(), list.end());

            for (AuraEffect* effect : effects)
                if (IsAffectedMount(effect->GetSpellInfo()))
                    ApplyRidingSpeed(player, effect);
        }
    }
}

class RidingSpeedWorldScript : public WorldScript
{
public:
    RidingSpeedWorldScript() : WorldScript("RidingSpeedWorldScript", { WORLDHOOK_ON_BEFORE_CONFIG_LOAD }) { }

    void OnBeforeConfigLoad(bool reload) override
    {
        ridingSpeedConfig.Initialize(reload);
    }
};

class RidingSpeedUnitScript : public UnitScript
{
public:
    RidingSpeedUnitScript() : UnitScript("RidingSpeedUnitScript", true, { UNITHOOK_ON_AURA_APPLY }) { }

    // Also runs for auras restored at login
    void OnAuraApply(Unit* unit, Aura* aura) override
    {
        if (!ridingSpeedConfig.GetConfigValue<bool>(RidingSpeedConfig::ENABLED))
            return;

        Player* player = unit->ToPlayer();
        if (!player || aura->IsRemoved())
            return;

        if (!IsAffectedMount(aura->GetSpellInfo()))
            return;

        for (uint8 i = 0; i < MAX_SPELL_EFFECTS; ++i)
            if (AuraEffect* effect = aura->GetEffect(i))
                ApplyRidingSpeed(player, effect);
    }
};

class RidingSpeedPlayerScript : public PlayerScript
{
public:
    RidingSpeedPlayerScript() : PlayerScript("RidingSpeedPlayerScript",
        { PLAYERHOOK_ON_LEARN_SPELL, PLAYERHOOK_ON_FORGOT_SPELL }) { }

    // A new riding rank or 310% mount applies to the current mount right away
    void OnPlayerLearnSpell(Player* player, uint32 /*spellId*/) override
    {
        if (!ridingSpeedConfig.GetConfigValue<bool>(RidingSpeedConfig::ENABLED))
            return;

        RefreshRidingSpeed(player);
    }

    void OnPlayerForgotSpell(Player* player, uint32 /*spellId*/) override
    {
        if (!ridingSpeedConfig.GetConfigValue<bool>(RidingSpeedConfig::ENABLED))
            return;

        RefreshRidingSpeed(player);
    }
};

void AddRidingSpeedScripts()
{
    new RidingSpeedWorldScript();
    new RidingSpeedUnitScript();
    new RidingSpeedPlayerScript();
}
