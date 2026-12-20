#pragma once
#include <string>
#include "Equipment.h"

enum class QuestType {
    Kill,       // matar N inimigos
    KillBoss,   // matar o boss
    Collect,    // coletar N itens
    CollectRare,// coletar N itens raros ou superiores
    ClosePortal,// fechar N portais de anomalia
    Zone        // chegar a uma zona especifica
};

struct Quest {
    std::string id;
    std::string title;
    std::string description;
    std::string npcOwner;  // nome do NPC que da a quest
    QuestType   type            = QuestType::Kill;
    int         target          = 5;
    int         current         = 0;
    int         targetEnemyType = -1; // -1 = any enemy / boss depending on type
    int         targetZoneId    = -1; // -1 = any zone
    bool        active          = true;
    bool        completed  = false;
    bool        rewardGiven= false;
    float       rewardHP   = 0.0f;
    int         rewardXP   = 0;
    Equipment   rewardEquip;

    Quest() = default;
    Quest(const std::string& id, const std::string& title, const std::string& desc,
          const std::string& npc, QuestType t, int tgt);

    void        updateProgress(int amount);
    bool        isComplete() const;
    std::string getProgressText() const;
    void        complete();
};
