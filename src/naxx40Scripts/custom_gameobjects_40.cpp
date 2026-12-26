#include "ScriptMgr.h"
#include "ScriptedCreature.h"
#include "SpellAuraEffects.h"
#include "SpellScript.h"
#include "GameObjectAI.h"
#include "CellImpl.h"
#include "GridNotifiers.h"
#include "GridNotifiersImpl.h"
#include "Player.h"
#include "naxxramas.h"
#include "IndividualProgression.h"

// Sends a player to Naxxramas 40 if their progression allows it. Bots of the group always come along, other players standing
// near only with bringPlayers.
static bool EnterNaxxramas40(Player* player, bool bringPlayers)
{
    if (!player || !player->IsInWorld())
        return false;

    ChatHandler handler(player->GetSession());
    Group* group = player->GetGroup();

    if (player->GetLevel() <= 70)
    {
        bool allowed = true;

        if (sIndividualProgression->hasPassedProgression(player, PROGRESSION_TBC_TIER_5)) // death knights
        {
            handler.PSendSysMessage("Your progression level is too high.");
            allowed = false;
        }

        if (sIndividualProgression->requireNaxxStrath)
        {
            if (player->GetQuestStatus(NAXX40_ENTRANCE_FLAG) == QUEST_STATUS_COMPLETE) {}
            else
            {
                handler.PSendSysMessage("You need to enter through Stratholme first. (RequireNaxxStrathEntrance is enabled)");
                allowed = false;
            }
        }

        if (!sIndividualProgression->isAttuned(player))
        {
            handler.PSendSysMessage("You are not attuned to Naxxramas.");
            allowed = false;
        }

        if (!allowed)
            return false;

        if (group)
        {
            group->SetRaidDifficulty(RAID_DIFFICULTY_10MAN_HEROIC);

            for (GroupReference* itr = group->GetFirstMember(); itr; itr = itr->next())
            {
                Player* member = itr->GetSource();
                if (!member)
                    continue;

                if (sIndividualProgression->isBotAccount(member))
                {
                    member->SetRaidDifficulty(RAID_DIFFICULTY_10MAN_HEROIC);
                    member->TeleportTo(533, 3005.51f, -3434.64f, 304.195f, 6.2831f);
                    continue;
                }

                if (!bringPlayers || member == player) // not checking the player who is using the teleporter again
                    continue;

                bool allowed = true;

                if (sIndividualProgression->requireNaxxStrath)
                {
                    if (member->GetQuestStatus(NAXX40_ENTRANCE_FLAG) == QUEST_STATUS_COMPLETE) {}
                    else
                    {
                        handler.PSendSysMessage("|cff00ffff{}|r needs to enter through Stratholme first. (RequireNaxxStrathEntrance is enabled)", member->GetName());
                        allowed = false;
                    }
                }

                if (sIndividualProgression->hasPassedProgression(member, PROGRESSION_TBC_TIER_5)) // death knights
                {
                    handler.PSendSysMessage("|cff00ffff{}|r progression level is too high.", member->GetName());
                    allowed = false;
                }

                if (!sIndividualProgression->isAttuned(member))
                {
                    handler.PSendSysMessage("|cff00ffff{}|r is not attuned to Naxxramas.", member->GetName());
                    allowed = false;
                }

                if (member->IsGameMaster())
                {
                    handler.PSendSysMessage("|cff00ffff{}|r is a GM.", member->GetName());
                    allowed = true;
                }

                if (allowed)
                {
                    handler.PSendSysMessage("|cff00ffff{}|r is allowed to enter.", member->GetName());
                    member->SetRaidDifficulty(RAID_DIFFICULTY_10MAN_HEROIC);

                    if (player->GetDistance(member) <= 30.0f && member->GetMapId() != 533) // teleport only if the player is close enough and not already in naxxramas
                        member->TeleportTo(533, 3005.51f, -3434.64f, 304.195f, 6.2831f);
                }
            }
        }

        player->SetRaidDifficulty(RAID_DIFFICULTY_10MAN_HEROIC);
        player->TeleportTo(533, 3005.51f, -3434.64f, 304.195f, 6.2831f);
        return true;
    }
    else
    {
        handler.PSendSysMessage("You need to be level 70 or below to enter this version of Naxxramas.");
    }

    return false;
}

class gobject_naxx40_tele : public GameObjectScript
{
public:
    gobject_naxx40_tele() : GameObjectScript("gobject_naxx40_tele") { }

    struct gobject_naxx40_teleAI: GameObjectAI
    {
        explicit gobject_naxx40_teleAI(GameObject* object) : GameObjectAI(object) { };

    };

    GameObjectAI* GetAI(GameObject* object) const override
    {
        return new gobject_naxx40_teleAI(object);
    }

    bool OnGossipHello(Player* player, GameObject* /*go*/) override
    {
        return EnterNaxxramas40(player, true);
    }
};

// The vanilla entrance in Plaguewood (181476): walk into the portal. Its area trigger 4055 is gone from the 3.3.5 client, so
// the portal looks for players itself.
class gobject_naxx40_portal : public GameObjectScript
{
public:
    gobject_naxx40_portal() : GameObjectScript("gobject_naxx40_portal") { }

    struct gobject_naxx40_portalAI : public GameObjectAI
    {
        explicit gobject_naxx40_portalAI(GameObject* object) : GameObjectAI(object) { }

        void UpdateAI(uint32 diff) override
        {
            if (_checkTimer > diff)
            {
                _checkTimer -= diff;
                return;
            }
            _checkTimer = CHECK_INTERVAL;

            std::vector<Player*> players;
            Acore::AnyPlayerInObjectRangeCheck check(me, RADIUS, false);
            Acore::PlayerListSearcher<Acore::AnyPlayerInObjectRangeCheck> searcher(me, players, check);
            Cell::VisitObjects(me, searcher, RADIUS);

            GuidSet inside;
            for (Player* player : players)
            {
                if (player->IsBeingTeleported() || sIndividualProgression->isBotAccount(player))
                    continue;

                inside.insert(player->GetGUID());
                if (_inside.count(player->GetGUID())) // refused, told why once
                    continue;

                if (player->IsAlive())
                    EnterNaxxramas40(player, false);
                else if (player->HasPlayerFlag(PLAYER_FLAGS_GHOST) && player->GetCorpseLocation().GetMapId() == MAP_NAXXRAMAS)
                {
                    // back to the body: entering the instance resurrects
                    player->SetRaidDifficulty(RAID_DIFFICULTY_10MAN_HEROIC);
                    player->TeleportTo(MAP_NAXXRAMAS, 3005.51f, -3434.64f, 304.195f, 6.2831f);
                }
            }
            _inside = std::move(inside);
        }

    private:
        static constexpr uint32 CHECK_INTERVAL = 500;
        static constexpr float RADIUS = 7.0f;

        uint32 _checkTimer = CHECK_INTERVAL;
        GuidSet _inside;
    };

    GameObjectAI* GetAI(GameObject* object) const override
    {
        return new gobject_naxx40_portalAI(object);
    }
};

void AddSC_custom_gameobjects_40()
{
    new gobject_naxx40_tele();
    new gobject_naxx40_portal();
}
