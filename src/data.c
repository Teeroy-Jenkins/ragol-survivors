// All game tables. Tune freely; DESIGN.md describes the intent.
#include "common.h"

const ClassDef g_classes[NUM_CLASSES] = {
    // name        race              mdl  hp  atp mst spd  start      and passive (the Photon Blast comes from the equipped MAG)
    // signatures (rework 2026-12-10c, user-tuned): name, then the two description lines on the class select
    { "HUmar",     "Hunter / Human",     'A', 132,  125, 65, 100, I_SABER,    0, PASS_COMBO,      "Every 3rd swing of each melee",  RGB(230, 90, 60),   "Combo Finisher", "weapon hits x1.8" },
    { "HUnewearl", "Hunter / Newman",  'B', 95, 108, 112, 105, I_SLICER,  0, PASS_SPELLBLADE,  "Melee hits cut technique",       RGB(240, 150, 200), "Spellblade",     "cooldowns, stacking" },
    { "HUcast",    "Hunter / Android",   'C', 100, 135, 0,  92, I_SWORD,     1, PASS_HEAVY,      "Armor +50%; under 35% HP",       RGB(200, 60, 60),   "Heavy Frame",    "melee damage +35%" },
    { "HUcaseal",  "Hunter / Android", 'J', 95, 125, 0, 105, I_DAGGER,    1, PASS_ASSASSIN,   "+10% crit chance, and crits",    RGB(200, 200, 220), "Assassin",       "deal x2.5 damage (not x2)" },
    { "RAmar",     "Ranger / Human",     'D', 130, 110, 80, 100, I_HANDGUN,  0, PASS_GUN_COUNT,  "+1 projectile on every gun",     RGB(70, 120, 220),  "Gunslinger",     "" },
    { "RAmarl",    "Ranger / Human",   'L', 110,  115, 90, 105, I_SHOT,     0, PASS_MEDIC,      "Starts with Resta.", RGB(230, 230, 240), "Field Medic", "Resta casts: guns +5% damage for 3s" },
    { "RAcast",    "Ranger / Android",   'E', 102,  132, 0,  92, I_RIFLE,     1, PASS_SNIPER,     "Guns pierce +1; +1% gun dmg", RGB(150, 120, 210), "Sniper",         "per 50 px away (max +10%)" },
    { "RAcaseal",  "Ranger / Android", 'F',  95, 130, 0, 100, I_MECHGUN,   1, PASS_GAMBLER,    "+10% luck, +1 Reroll and",       RGB(240, 170, 60),  "Gambler",        "+1 Banish every run" },
    { "FOmar",     "Force / Human",     'K', 100,  90, 128, 100, I_FOIE,    0, PASS_OVERLOAD,   "Every 10th technique cast",      RGB(160, 80, 200),  "Overload",       "fires twice (not Resta/Grants)" },
    { "FOmarl",    "Force / Human",   'G', 100,  80, 130, 105, I_BARTA,   0, PASS_SHIFTA,     "Resta heals +20% and gives", RGB(120, 200, 240), "Shifta / Deband", "+10% dmg, -10% taken for 3 s" },
    { "FOnewm",    "Force / Newman",    'H', 92,  88, 130, 105, I_ZONDE,   0, PASS_FLOW,       "Each tech element you hit with:", RGB(250, 220, 90),  "Elemental Flow", "+4% tech area for 1 s (max +20%)" },
    // glass cannon (user 2026-12-10c): techniques +15%, max HP 85 -> 72 (-15%, shown in the HP bar)
    { "FOnewearl", "Force / Newman",  'I',  65,  76, 132, 108, I_GIFOIE,  0, PASS_GLASS,      "Techniques +15%, but the", RGB(250, 130, 170), "Glass Cannon",  "lowest max HP of any class" },
};

const ItemDef g_items[NUM_ITEMS] = {
    // name          desc                                   evo                    kind      dmg  cd    area  speed dur  cnt prc  evo unit
    { "Saber",       "Arc slash at the nearest enemy",           "DB's Saber",          K_WEAPON, 25, 1.00f, 90,  0,   0.18f, 1, 99, U_POWER, RGB(120, 220, 255), "Slashes all the way around you" },
    { "Sword",       "Slow, huge cleave",                   "Flowen's Sword",      K_WEAPON, 36, 1.80f, 130, 0,   0.25f, 1, 99, U_BATTLE, RGB(255, 240, 160), "Each cleave also fires 3 crescents of light" },
    { "Dagger",      "Fast stabs at the nearest enemies",   "Ripper",              K_WEAPON, 15, 0.45f, 67,  0,   0.12f, 2, 99, U_LEGS,  RGB(200, 255, 200), "+2 stabs; some stabs always crit" },
    { "Partisan",    "Long piercing thrust",                "Gae Bolg",            K_WEAPON, 90 , 1.30f, 143, 0,   0.20f, 1, 99, U_POWER, RGB(180, 200, 255), "Thrusts in 3 directions at once" },
    { "Slicer",      "Boomerang disc, pierces",             "Slicer of Assassin",  K_WEAPON, 21, 1.60f, 11.4f,  420, 1.80f, 1, 99, U_LUCK,  RGB(140, 255, 220), "+2 discs; some discs always crit" },
    { "Handgun",     "Shoots the nearest enemy",            "Varista",             K_GUN, 38 , 0.72f, 3,   680, 1.20f, 1, 7,  U_ARMS,  RGB(255, 255, 140), "+1 shot, +1 pierce" },   // was 18 dmg / 0.56 s, +1 shot per 3 lv, evo +2: Varista out-damaged everything 2-3x (user 2026-12-05)
    { "Rifle",       "Long piercing shot",   "Frozen Shooter",      K_GUN, 52 , 1.40f, 513, 0,   0.15f, 1, 99, U_MAG,   RGB(255, 200, 120), "Shots can freeze (35%)" },
    { "Mechgun",     "3-round bursts",                      "Yasminkov 9000M",     K_GUN, 19,  0.90f, 4,   720, 1.00f, 3, 1,  U_POWER, RGB(255, 230, 100), "+2 rounds per burst" },
    { "Shot",        "Shotgun spread at the nearest enemy",       "Spread Needle",       K_GUN, 16.1 , 1.15f, 5, 620, 0.75f, 5, 1,  U_LUCK,  RGB(255, 180, 80), "+3 pellets, +2 pierce, +25% range, wider fan" },
    { "Foie",        "Fireball volley at the nearest foe",         "Foie Lv.30",          K_TECH, 38.0, 1.20f, 38,  300, 2.00f, 1, 1,  U_MIND,  RGB(255, 120, 40), "Fires a second volley" },
    // Gifoie (draft 2): spirals wind out from you; area = how far + how long; lifetime > cooldown, so layers overlap
    { "Gifoie",      "Fire spirals winding out from you",   "Gifoie Lv.30",        K_TECH, 20, 3.00f, 153, 1.6f,4.50f, 2, 99, U_TP,    RGB(255, 90, 30), "+2 spiral arms" },
    { "Rafoie",      "Big explosions on random enemies",    "Rafoie Lv.30",        K_TECH, 52, 1.95f, 63,  0,   0.40f, 1, 99, U_MIND,  RGB(255, 60, 20), "+1 explosion" },
    { "Barta",       "Ice line at the nearest, can freeze", "Barta Lv.30",         K_TECH, 56, 1.50f, 216, 0,   0.30f, 1, 99, U_TP,    RGB(150, 220, 255), "Freeze chance 50%" },
    { "Rabarta",     "Ice nova around you, can freeze",     "Rabarta Lv.30",       K_TECH, 48, 3.20f, 117, 260, 0.60f, 1, 99, U_MIND,  RGB(170, 230, 255), "Freeze chance 60%" },
    { "Zonde",       "Lightning on the nearest enemies",    "Zonde Lv.30",         K_TECH, 30, 1.60f, 34,  0,   0.25f, 2, 99, U_TECHNIQUE, RGB(255, 255, 120), "+2 strikes" },
    { "Gizonde",     "Chain lightning",                     "Gizonde Lv.30",       K_TECH, 30, 2.00f, 124, 0,   0.25f, 6, 99, U_TECHNIQUE, RGB(230, 230, 90), "+4 chain jumps" },
    { "Grants",      "Holy pillar on the toughest enemy",   "Grants Lv.30",        K_TECH, 165, 2.25f, 47.5f,  0,   0.50f, 1, 99, U_MIND,  RGB(255, 255, 230), "Bigger pillar (+30% area)" },
    { "Megid",       "Dark bolts, may curse (+10% HP)",        "Megid Lv.30",         K_TECH, 60, 2.20f, 14,  260, 2.00f, 2, 10,  U_LUCK,  RGB(160, 60, 200), "+1 bolt, +2 pierce, +7% curse" },
    // Resta: part of the overheal becomes a shield, 10% (Lv1) .. 50% (Lv.30 / Snow Queen) of max HP at most
    { "Resta",       "Heals you; overheal becomes a shield", "Resta Lv.30",        K_TECH,   6,  7.80f, 90,  0,   0.60f, 1, 0,  U_HP,    RGB(120, 255, 160), "Heals 60% more, full shield" },
    // traps (androids only) are strong to make up for having no techniques; color = the trap's glowing core
    { "Damage Trap", "Floating mine, big explosion",        "Damage Trap+",        K_TRAP, 18, 2.10f, 84,  0,   2.5f, 1, 99, U_POWER, RGB(255, 70, 50),   "+1 mine per throw, bigger blast" },
    { "Freeze Trap", "Freezes everything around it (1.2s)",  "Freeze Trap+",        K_TRAP, 10, 3.20f, 106, 0,   2.5f, 1, 99, U_TECHNIQUE, RGB(90, 170, 255),  "+1 mine per throw" },
    { "Confuse Trap","Enemies wander, take +10% damage",    "Confuse Trap+",       K_TRAP, 12, 4.40f, 116, 0,   2.5f, 1, 99, U_LUCK,  RGB(255, 220, 60),  "+1 mine per throw, confusion lasts 5.5 s" },
    // armors (one per run, Lv1-8): passives only, no on-hit effects (draft 2). armor (DFP) = dfp + 0.5 per level
    { "Shock Frame",  "Lightning techs chain to +1 foe",      "Electro Frame",       K_ARMOR,  0,  0,     0,   0,   0,    1, 0,  U_TECHNIQUE, RGB(255, 240, 110), "Lightning chains to +1 more foe", 1.0f },
    { "Psy Armor",    "+12.5% knockback per level",    "Spirit Garment",      K_ARMOR,  0,  0,     0,   0,   0,    1, 0,  U_MAG,   RGB(200, 150, 255), "Max knockback kept; a PB heals 25%", 1.0f },
    { "Cross Armor",  "+2% dodge per level; speed burst on dodge", "Sense Plate",        K_ARMOR,  0,  0,     0,   0,   0.2f, 1, 0,  U_LEGS,  RGB(150, 230, 255), "+8% dodge, longer speed burst", 0.8f },
    { "Brave Armor",  "+3% damage per level while above 50% HP",    "DB's Armor",          K_ARMOR,  0,  0,     0,   0,   0,    1, 0,  U_POWER, RGB(255, 170, 90),  "Bonus x1.5 at any HP, +10% crit", 0.5f },
    // barriers (one per run): they protect you. armor = dfp + 0.25 per level
    { "Barrier",      "A bubble blocks one hit, recharges",   "Kasami Bracer",       K_BARRIER,0,  14.0f, 0,   0,   0,    1, 0,  U_ABILITY, RGB(140, 200, 255), "Holds 2 bubbles, recharges 40% faster", 1.0f },
    { "Flame Barrier","Fire burst pushes close foes away",      "Red Ring",        K_BARRIER,4,  CFG_FLAMEB_CD, 60,  0,   0,    1, 0,  U_HP,    RGB(255, 110, 50),  "Bigger burst, stronger push", 0.5f },
    { "Freeze Barrier","Freezing pulse around you every 7 s", "Standstill Shield",   K_BARRIER,6,  7.00f, 110, 0,   1.6f, 1, 0,  U_TECHNIQUE, RGB(120, 210, 255), "Pulse every 5 s, 25% bigger", 0.5f },
    { "Regenerate Gear","Regenerates 0.12 HP/s per level", "Safety Heart",       K_BARRIER,0,  0,     0,   0,   0,    1, 0,  U_HP,    RGB(120, 255, 170), "Regen x2, x3 below 30% HP", 0.5f },
    // combo rares: made from two evolved items by a red box (g_combos); already rare (evo_name = name), never offered
    { "Lavis Cannon", "Slashes all around + photon cannon",   "Lavis Cannon",        K_WEAPON, 30.5, 0.95f, 104, 470, 0.2f, 1, 99, -1, RGB(255, 120, 110), "Saber + Rifle" },
    { "Blade Dance",  "A storm of stabs and discs",           "Blade Dance",         K_WEAPON, 13.3, 0.42f, 72,  900, 1.6f, 5, 99, -1, RGB(200, 255, 220), "Dagger + Slicer" },
    { "Vjaya",        "Huge cleave + a fan of 5 thrusts",     "Vjaya",               K_WEAPON, 53.1, 1.30f, 158, 0,   0.25f,5, 99, -1, RGB(200, 210, 255), "Sword + Partisan" },
    { "H&S25 Justice","Bursts of 8 rounds at many targets",   "H&S25 Justice",       K_GUN, 31.2, 0.80f, 5,   560, 1.0f, 8, 8,  -1, RGB(255, 240, 150), "Handgun + Mechgun" },
    { "Baranz Launcher","Spread of exploding shells",         "Baranz Launcher",     K_GUN, 18.3 , 1.00f, 41,  440, 0.95f,8, 2,  -1, RGB(255, 160, 70),  "Shot + Bazooka" },   // was "Crush Bullet" (2026-12-10b: PSO's Baranz Launcher is the exploding-shot one)
    { "Psycho Wand",  "Fireballs that burst like Rafoie", "Psycho Wand",         K_TECH, 21.0, 1.10f, 74,  320, 2.0f, 3, 1,  -1, RGB(255, 110, 40),  "Foie + Rafoie" },
    { "Ice Staff: Dagon","Ice lines 4 ways + a cold cone",     "Ice Staff: Dagon",     K_TECH, 56.8, 1.40f, 234, 0,   0.6f, 4, 99, -1, RGB(160, 225, 255), "Barta + Gibarta" },
    { "Storm Wand: Indra","Strikes that chain to 4 more foes", "Storm Wand: Indra",    K_TECH, 55  , 1.20f, 135, 0,   0.25f,5, 99, -1, RGB(255, 250, 130), "Zonde + Gizonde" },
    { "Soul Banish",  "Holy pillars + dark bolts, may curse",  "Soul Banish",         K_TECH, 140.3 , 2.20f, 54,  280, 2.0f, 3, 6,  -1, RGB(210, 120, 255), "Grants + Megid" },
    { "Frost Chaos Mine","Mines that freeze AND confuse",     "Frost Chaos Mine",    K_TRAP, 28.2, 2.60f, 113, 0,   2.5f, 3, 99, -1, RGB(170, 140, 255), "Freeze Trap + Confuse Trap" },
    // ---- item overhaul 2026-12-10 (draft 2). Numbers sit next to their nearest existing item.
    { "Katana",       "A crescent wave toward the nearest foe", "Agito",        K_WEAPON, 34.9, 1.40f, 240, 0,   0.20f, 1, 99, U_BATTLE, RGB(200, 230, 255), "Wider, longer wave" },
    { "Twin Swords",   "Two slashes at the 2 nearest foes",    "Asuka",               K_WEAPON, 33  , 0.80f, 76,  0,   0.14f, 2, 99, U_LEGS,  RGB(255, 200, 230), "4 slashes, at the 4 nearest" },
    { "Bazooka",      "One big shell at the densest crowd",   "Ano Bazooka",          K_GUN, 62, 1.90f, 81,  300, 0,     1, 99, U_ARMS,  RGB(255, 150, 90),  "Bigger blast + a burning patch" },
    { "Gibarta",      "Cone of cold, high freeze chance",     "Gibarta Lv.30",       K_TECH, 76, 1.50f, 135, 0,   0.30f, 1, 99, U_TECHNIQUE, RGB(180, 235, 255), "Wider cone; frozen kills freeze the closest foe" },
    { "Giga Frame","+4% shot speed and range per level",   "Ranger Field",        K_ARMOR,  0,  0,     0,   0,   0,    1, 0,  U_ARMS,  RGB(170, 200, 140), "+5% shot speed and range per level", 0.8f },
    { "Grand Armor","+2.25% melee area per level",              "Black Hound Cuirass", K_ARMOR,  0,  0,     0,   0,   0,    1, 0,  U_BATTLE, RGB(230, 120, 120), "+2.8% melee area per level, knockback x1.5", 0.8f },
    { "Sacred Cloth", "Kills give you a shield",              "Morning Prayer",      K_ARMOR,  0,  0,     0,   0,   0,    1, 0,  U_TECHNIQUE,  RGB(240, 240, 255), "Twice the shield, up to 50% of max HP", 0.8f },
    { "Dragon Frame", "+6% crit damage per level",             "Flame Garment",            K_ARMOR,  0,  0,     0,   0,   0,    1, 0,  U_LUCK,  RGB(220, 50, 60),   "+7.5% crit damage per level", 0.8f },
    { "Plasma Barrier","Deletes an enemy shot every few s",    "Yata Mirror",         K_BARRIER,20, 8.00f, 0,   0,   0,    1, 0,  U_LUCK,  RGB(150, 120, 255), "Faster; the shot flies back at a foe", 0.5f },
    { "Hard Shield",  "Foes near you move slower",            "Shield of Delsaber",  K_BARRIER,0,  0,     110, 0,   0,    1, 0,  U_ARMS,  RGB(170, 190, 210), "Bigger aura, stronger slow", 0.5f },
    { "Sange & Yasha","Katana waves flanked by twin slashes", "Sange & Yasha",       K_WEAPON, 68.5, 1.10f, 189, 0,   0.35f, 2, 99, -1, RGB(230, 210, 255), "Katana + Twin Swords" },
    { "Final Impact", "Rifle line + a wide beam both ways",   "Final Impact",        K_GUN, 77.8   , 2.00f, 56,  580, 0.35f, 1, 99, -1, RGB(170, 235, 255), "Rifle + Launcher" },   // area = beam half-width, speed = beam length
    { "Magical Piece","Fire spirals that throw lightning","Magical Piece", K_TECH, 55, 2.60f, 162, 1.8f,4.50f, 3, 99, -1, RGB(255, 170, 60),  "Gifoie + Gizonde" },
    { "Snow Queen",   "Frost nova that heals and shields",    "Snow Queen",          K_TECH, 200 , 4.00f, 135, 0,   0.60f, 1, 99, -1, RGB(200, 245, 255), "Rabarta + Resta" },
    { "Meteor Smash",  "Mines that call down a shell",         "Meteor Smash",         K_TRAP, 49.9, 2.60f, 99, 300, 2.5f, 2, 99, -1, RGB(255, 120, 60),  "Damage Trap + Bazooka" },
    // gear sets: an evolved armor + an evolved barrier, both effects kept; the barrier slot is freed.
    // desc = what the two evolved parts do (user 2026-12-13), evo_desc = the parts
    { "Guard Wave",   "More knockback, PBs heal, 2 bubbles",       "Guard Wave",          K_ARMOR,  0,  0, 0, 0, 0, 1, 0, -1, RGB(190, 170, 255), "Spirit Garment + Kasami Bracer" },
    { "DF Field",     "Speed bursts on dodge; deflects shots",            "DF Field",            K_ARMOR,  0,  0, 0, 0, 0, 1, 0, -1, RGB(150, 180, 255), "Sense Plate + Yata Mirror" },
    { "Luminous Field","+Damage and crit; fire bursts push foes away",               "Luminous Field",      K_ARMOR,  0,  0, 0, 0, 0, 1, 0, -1, RGB(255, 190, 110), "DB's Armor + Red Ring" },
    { "Aura Field",  "Lightning chains further; a fast freezing pulse",    "Aura Field",         K_ARMOR,  0,  0, 0, 0, 0, 1, 0, -1, RGB(200, 240, 180), "Electro Frame + Standstill Shield" },
    { "Revival Cuirass",   "Faster, longer shots; strong HP regen",    "Revival Cuirass",          K_ARMOR,  0,  0, 0, 0, 0, 1, 0, -1, RGB(140, 240, 170), "Ranger Field + Safety Heart" },
    { "Guardian Armor",  "Bigger melee area + knockback, slow aura",    "Guardian Armor",         K_ARMOR,  0,  0, 0, 0, 0, 1, 0, -1, RGB(220, 150, 140), "Black Hound Cuirass + Shield of Delsaber" },
    { "Holiness Armor",   "Kills give shield; strong HP regen",          "Holiness Armor",          K_ARMOR,  0,  0, 0, 0, 0, 1, 0, -1, RGB(240, 250, 230), "Morning Prayer + Safety Heart" },
    { "Ignition Cloak",  "More crit damage; 2 hit-blocking bubbles",           "Ignition Cloak",         K_ARMOR,  0,  0, 0, 0, 0, 1, 0, -1, RGB(230, 90, 110),  "Flame Garment + Kasami Bracer" },
    { "Launcher",     "Wide piercing beam", "Phonon Maser",        K_GUN, 74.4 , 2.20f, 45,  520, 0.35f, 1, 99, U_LUCK,  RGB(150, 230, 255), "Wider (+20%) beam" },
};

// keeps (user 2026-12-12b): BOTH parts' evolution perks, toned down (game.c fire code names each source); combo damage
// tuned to 0.45x-0.55x of the two parts held together (tools/combodps.sh). Parts with a second evolution need it.
const ComboDef g_combos[NUM_COMBOS] = {
    { I_SABER, I_RIFLE, I_LAVIS, "a ring every 3rd slash (40%); 15% freeze" }, { I_DAGGER, I_SLICER, I_BLADEDANCE, "+1 stab and +1 disc" },
    { I_SWORD, I_PARTISAN, I_VJAYA, "Gae Bolg's fan; Flowen crescent per cleave" }, { I_HANDGUN, I_MECHGUN, I_JUSTICE, "+1 round per burst, +1 pierce" },
    { I_SHOT, I_BAZOOKA, I_BARANZ, "every 3rd shell splits; +1 pierce; wider" }, { I_FOIE, I_RAFOIE, I_AGNI, "a 2nd volley (60%); a 3rd burst (60%)" },
    { I_BARTA, I_GIBARTA, I_DAGON, "4-way ice lines; frozen kills pass the freeze" }, { I_ZONDE, I_GIZONDE, I_INDRA, "+1 strike, +1 chain jump" },
    { I_GRANTS, I_MEGID, I_SOULBANISH, "holy ground (50%); bolts pierce +1" }, { I_FTRAP, I_CTRAP, I_FROSTCHAOS, "6.5 s confusion" },
    { I_KATANA, I_TWINSWORD, I_SANGE, "lightning trail (50%); +1 slash" }, { I_RIFLE, I_LAUNCHER, I_FIMPACT, "15% freeze; the beam lingers" },
    { I_GIFOIE, I_GIZONDE, I_MOTAV, "+1 spiral arm; bolts jump once (50%)" }, { I_RABARTA, I_RESTA, I_SNOWQUEEN, "60% freeze; heals 20% more" },
    { I_DTRAP, I_BAZOOKA, I_METEORMINE, "the shell splits; 15% bigger mine blasts" },
    // gear sets: armor first, barrier second
    { I_PSYARM, I_BARRIER, I_GUARDWAVE }, { I_CROSSARM, I_PLASMAB, I_DFFIELD }, { I_BRAVEARM, I_FLAMEB, I_LUMINOUS },
    { I_SHOCKF, I_FREEZEB, I_UNIONF }, { I_INFANTRY, I_REGENE, I_REGENESET }, { I_SAMURAI, I_HARDSH, I_SAMURAISET },
    { I_SACRED, I_REGENE, I_SACREDSET }, { I_CRIMSON, I_BARRIER, I_CRIMSONSET },
};

const Evo2Def g_evo2[NUM_EVO2] = {   // second evolution: +15% damage and one new behaviour (draft 2 buff budget)
    { I_KATANA,   U_BATTLE, "Orotiagito",    "The wave leaves a lightning trail" },
    { I_BAZOOKA, U_ARMS,   "Cannon Rouge",  "Shells split into 3 on impact" },
    { I_GIFOIE,   U_TP,     "Fire Scepter: Agni", "+1 spiral arm, spirals last 20% longer" },
    { I_GRANTS,   U_MIND,   "Mercurius Rod", "Pillars leave holy ground that keeps hurting" },
    { I_LAUNCHER, U_LUCK,   "Guilty Light",  "Beam lingers 0.5 s, burning what walks in" },
    // appended (made[] key 64 + index is saved): Excalibur, user 2026-12-12
    { I_SABER,    U_POWER,  "Excalibur",     "Every 3rd slash sends out a piercing ring" },
};
const char *item_slot_name(int item, int evo)
{
    int e = evo > 1 ? evo2_of(item) : -1;
    return e >= 0 ? g_evo2[e].name : evo ? g_items[item].evo_name : g_items[item].name;
}
int evo2_of(int item) { for (int i = 0; i < NUM_EVO2; i++) if (g_evo2[i].item == item) return i; return -1; }

#define KB(k) (1 << (k))
const UnitDef g_units[NUM_UNITS] = {
    // Lv1 = the plain name, Lv2-5 PSO tiers; Heavenly = "Lv6" + the extra (draft 2)
    { "Power",       "+10% melee/gun/trap damage", 5, { "Power", "Knight/Power", "General/Power", "Ogre/Power", "God/Power" }, KB(K_WEAPON) | KB(K_GUN) | KB(K_TRAP), "Hits on foes above 75% HP deal +25%", -1, -1 },
    { "Mind",        "+10% tech damage", 5, { "Mind", "Priest/Mind", "General/Mind", "Angel/Mind", "God/Mind" }, KB(K_TECH), "Technique kills burst for 30% of the hit", -1, -1 },
    { "Arms",        "-7% gun cooldown", 5, { "Arms", "Knight/Arms", "General/Arms", "Ogre/Arms", "God/Arms" }, KB(K_GUN), "+1 gun pierce; shots fork in 2 (10% dmg)", -1, -1 },
    { "Legs",        "+4% move speed", 5, { "Legs", "Knight/Legs", "General/Legs", "Ogre/Legs", "God/Legs" }, KB(K_ARMOR), "Adrenaline: getting hit gives +5% speed for 2 s", -1, -1 },
    { "HP",          "+20 max HP", 5, { "HP", "Knight/HP", "General/HP", "Ogre/HP", "God/HP" }, KB(K_BARRIER), "0.3 HP/s regen; once per run: Revive", -1, -1 },
    { "Ability",     "+8% EXP gain", 5, { "Ability", "Knight/Ability", "General/Ability", "Ogre/Ability", "God/Ability" }, REQ_ANY, "+0.1% to all stats per player level", -1, -1 },
    { "Luck",        "+5% crit, rarer drops", 5, { "Luck", "Knight/Luck", "General/Luck", "Ogre/Luck", "God/Luck" }, REQ_ANY, "Each crit: +2% crit chance for 1s (max +20%)", -1, -1 },
    { "Mag Booster", "+25% pickup radius, +5% PB charge", 5, { "Mag Booster", "Knight/Mag", "General/Mag", "Ogre/Mag", "God/Mag" }, REQ_ANY, "Photon Blasts pull in everything on screen", -1, -1 },
    { "Battle",      "-7% melee cooldown", 5, { "Battle", "Knight/Battle", "General/Battle", "Devil/Battle", "God/Battle" }, KB(K_WEAPON), "Melee kills cut that weapon's cooldown by 2%", -1, -1 },
    { "Technique",   "-7% tech/trap cooldown", 5, { "Technique", "Knight/Technique", "General/Technique", "Devil/Technique", "God/Technique" }, KB(K_TECH) | KB(K_TRAP), "Frozen kills burst into 8 ice shards", -1, -1 },
    { "TP",          "+3.75% tech area", 5, { "TP", "Knight/TP", "General/TP", "Ogre/TP", "God/TP" }, KB(K_TECH), "Technique crits explode for 10% of the hit", -1, -1 },
    // fused units (0.9.32): lead part +10%, other part in full (both at Heavenly strength, both perks), one unit slot freed
    { "V101",                 "Battle (+10%) and Power", 5, { 0 }, 0, NULL, U_BATTLE, U_POWER },
    { "Proof of Sword-Saint", "Luck (+10%) and Battle",  5, { 0 }, 0, NULL, U_LUCK, U_BATTLE },
    { "Gunner's Lore",        "Arms (+10%) and Power",   5, { 0 }, 0, NULL, U_ARMS, U_POWER },
    { "Smartlink",            "Luck (+10%) and Arms",    5, { 0 }, 0, NULL, U_LUCK, U_ARMS },
    { "V502",                 "Technique (+10%) and Mind", 5, { 0 }, 0, NULL, U_TECHNIQUE, U_MIND },
    { "Adept",                "Mind (+10%) and TP",      5, { 0 }, 0, NULL, U_MIND, U_TP },
    { "Divine Protection",    "HP (+10%) and Legs",      5, { 0 }, 0, NULL, U_HP, U_LEGS },
    { "Mag Resonance",        "Mag Booster (+10%) and Ability", 5, { 0 }, 0, NULL, U_MAG, U_ABILITY },
};
// every "+N" / "-N" in a per-level text times k (units: "+10% melee damage" at Lv3 -> "+30% melee damage").
// Gear texts marked "per lvl": every number is scaled and the marker dropped ("HP (0.12/s per lvl)" -> "HP (0.36/s)")
// "12", "0.12", "3.5" -> value, *e = first char after it (nxdk's strtof / strtod / atof are assert(0) stubs: calling one
// crashed every Xbox build since 0.8.3 at the first unit / gear text on a level-up card or the Equipment Info screen)
const char *dec_text(float v, int places, int trim)
{
    static char s_b[4][24]; static int s_i;   // (4 in one printf)
    char *b = s_b[s_i = (s_i + 1) & 3]; int p = 1, neg = v < 0;
    for (int k = 0; k < places; k++) p *= 10;
    unsigned q = (unsigned)((neg ? -v : v) * p + 0.5f);
    int n = snprintf(b, 24, "%s%u", neg && q ? "-" : "", q / p);
    if (places > 0) {
        b[n++] = '.';
        for (int k = p / 10; k > 0; k /= 10) b[n++] = (char)('0' + q / k % 10);
        if (trim) { while (b[n - 1] == '0') n--; if (b[n - 1] == '.') n--; }
        b[n] = 0;
    }
    return b;
}
static float parse_num(const char *s, const char **e)
{
    double m = 0, d = 1;   // digits as one integer over 10^decimals: the same nearest float as strtof
    while (*s >= '0' && *s <= '9') m = m * 10 + (*s++ - '0');
    if (*s == '.' && s[1] >= '0' && s[1] <= '9') for (s++; *s >= '0' && *s <= '9'; s++) { m = m * 10 + (*s - '0'); d *= 10; }
    *e = s;
    return (float)(m / d);
}
void scale_text(const char *s, float k, char *out, int n)
{
    int o = 0, all = strstr(s, "per lvl") != NULL || strstr(s, "per level") != NULL;
    while (*s && o < n - 12) {
        if (all && !strncmp(s, " per level", 10)) { s += 10; continue; }
        if (all && (!strncmp(s, " (per lvl)", 10) || !strncmp(s, "(per lvl)", 9) || !strncmp(s, " per lvl", 8))) { s += s[0] == '(' ? 9 : s[1] == '(' ? 10 : 8; continue; }
        int sg = (*s == '+' || *s == '-') && s[1] >= '0' && s[1] <= '9', un = all && *s >= '0' && *s <= '9' && (o == 0 || out[o - 1] == 0x20 || out[o - 1] == 0x28);
        if (sg || un) {
            const char *e; float v = parse_num(s + sg, &e) * k;
            if (sg) out[o++] = *s;
            o += v >= 9.95f || fabsf(v - (int)(v + 0.5f)) < 0.05f ? snprintf(out + o, n - o, "%d", (int)(v + 0.5f)) : snprintf(out + o, n - o, "%s", dec_text(v, v < 1 ? 2 : 1, 0));
            s = e;
        } else out[o++] = *s++;
    }
    out[o] = 0;
}

// a unit at its Heavenly strength: the totals ("+60% technique damage"); fused: lead x1.10 and other part in full
// (0.9.32: no downside any more), joined with ", "
void unit_heav_stats(int u, char *out, int n)
{
    const UnitDef *d = &g_units[u];
    if (!unit_is_fused(u)) { scale_text(d->desc, 6, out, n); return; }
    char a[96], b[96];
    scale_text(g_units[d->lead].desc, 6 * 1.10f, a, sizeof a);
    scale_text(g_units[d->other].desc, 6, b, sizeof b);
    snprintf(out, n, "%s, %s", a, b);
}
const char *unit_name_lv(int u, int lv, int heav)
{
    static char buf[4][40]; static int k;
    const UnitDef *d = &g_units[u];
    if (unit_is_fused(u)) return d->name;
    k = (k + 1) & 3;
    if (heav) { snprintf(buf[k], sizeof buf[k], "Heavenly/%s", u == U_MAG ? "Mag" : d->name); return buf[k]; }
    return d->tier[CLAMP(lv, 1, 5) - 1];
}

// class locks (draft 2): Hunters own Sword / Katana / Twin Swords, Rangers Rifle / Bazooka / Launcher, Forces Rafoie / Rabarta /
// Grants / Megid. Other roles unlock them per character: TP Material Lv10 = Hunter, Power Lv10 = Ranger, Mind Lv10 = Force.
int item_role_lock(int it)
{
    switch (it) {
    case I_SWORD: case I_KATANA: case I_TWINSWORD: return ROLE_HUNTER;
    case I_RIFLE: case I_BAZOOKA: case I_LAUNCHER: return ROLE_RANGER;
    case I_RAFOIE: case I_RABARTA: case I_GRANTS: case I_MEGID: return ROLE_FORCE;
    default: return -1;
    }
}
static int role_mat(int role) { return role == ROLE_HUNTER ? MAT_TP : role == ROLE_RANGER ? MAT_POWER : MAT_MIND; }
// another role's items: open once the material is at Lv10 (role_reached), in runs only while switched on (X on the
// material, 0.9.31 user 2026-12-18: off by default)
int role_reached(int cls, int role)
{
    if (role < 0 || class_role(cls) == role) return 1;
    if (role == ROLE_FORCE && g_classes[cls].android) return 0;   // androids have no techniques at all
    return g_save.mats[cls][role_mat(role)] >= 10;
}
int role_on(int cls, int role) { return role >= 0 && role < 3 && (g_save.role_on[cls] >> role & 1); }
int role_unlocked(int cls, int role)
{
    if (role < 0 || class_role(cls) == role) return 1;
    return role_reached(cls, role) && role_on(cls, role);
}
int mat_role(int mat, int cls)   // the other role whose items this material opens for the character, -1 none
{
    for (int role = 0; role < 3; role++) {
        if (role_mat(role) != mat || class_role(cls) == role) continue;
        if (role == ROLE_FORCE && g_classes[cls].android) continue;
        return role;
    }
    return -1;
}
int mat_role_text(int mat, int cls, char *buf, int n)
{
    static const char *what[3] = { "Hunter weapons (Sword, Katana, Twin Swords)", "Ranger guns (Rifle, Bazooka, Launcher)", "Force techs (Rafoie, Rabarta, Grants, Megid)" };
    for (int role = 0; role < 3; role++) {
        if (role_mat(role) != mat || class_role(cls) == role) continue;   // own role: already unlocked, not shown
        if (role == ROLE_FORCE && g_classes[cls].android) continue;
        snprintf(buf, n, "%s %s", g_save.mats[cls][mat] >= 10 ? "Unlocked:" : "Lv10:", what[role]);
        return 1;
    }
    buf[0] = 0; return 0;
}

const PBDef g_pbs[NUM_PB] = {   // (user 2026-12-10: effects swapped around, none lasts over 4 s; numbers in config.h CFG_PB_*)
    { "Farlla",         "Three rings of fire",     RGB(255, 140, 60),  CFG_PB_CHARGE_FAST },
    { "Estlla",         "24 homing missiles",          RGB(255, 210, 90),  CFG_PB_CHARGE_FAST },
    { "Golla",          "Shockwave and lightning",            RGB(180, 150, 255), CFG_PB_CHARGE_SLOW },
    { "Pilla",          "Blast and pillars of light",       RGB(255, 80, 80),   CFG_PB_CHARGE_SLOW },
    { "Leilla",         "Full heal",                   RGB(120, 255, 170), CFG_PB_CHARGE_SLOWEST },
    { "Mylla & Youlla", "Damage x2.5, defense x1.5",   RGB(160, 200, 255), CFG_PB_CHARGE_SLOW },
};

// Photon Blast menu: what each blast does, in full (the menu wraps it to its box; keep in step with photon_blast() in game.c)
const char *g_pb_detail[NUM_PB] = {
    "Three rings of fire roll out around you. Medium damage, x4 on bosses.",
    "24 homing missiles chase the enemies around you. Medium damage.",
    "A shockwave across the screen (x4 on bosses), then 12 lightning bolts.",
    "A very strong blast close around you, then pillars of light. x4 on bosses.",
    "Restores all of your HP at once. Auto cast waits until your HP is under 50%.",
    "For 4 seconds you deal 2.5x damage and take a third less damage (defense x1.5).",
};

// rework 2026-12-10c: Viridia / Skyly / Oran Hunter, Greenill / Purplenum / Redria Ranger, Bluefull / Pinkal / Whitill Force,
// Yellowboze jack of all trades (leans: one weapon, gun and technique - traps for androids - rolled each run).
const SecIdDef g_secids[NUM_SECID] = {
    { "Viridia",    "Melee area +10%",              { I_PARTISAN, I_KATANA, I_SWORD, -1 },    RGB(60, 200, 80) },
    { "Greenill",   "Guns pierce +1",               { I_RIFLE, I_LAUNCHER, I_HANDGUN, -1 },   RGB(150, 230, 60) },
    { "Skyly",      "Melee crit chance +8%",        { I_SABER, I_SWORD, I_KATANA, -1 },       RGB(80, 200, 240) },
    { "Bluefull",   "Freeze chance +10%, techs +5%", { I_BARTA, I_GIBARTA, I_GIZONDE, -1 },   RGB(60, 110, 240) },
    { "Purplenum",  "Gun cooldown -8%",             { I_MECHGUN, I_HANDGUN, I_SHOT, -1 },     RGB(170, 80, 230) },
    { "Pinkal",     "Resta +25%, Grants +10%",      { I_RESTA, I_RABARTA, I_GRANTS, -1 },     RGB(250, 140, 200) },
    { "Redria",     "Gun area +15%, +10 max HP",    { I_BAZOOKA, I_SHOT, I_LAUNCHER, -1 },    RGB(230, 50, 50) },
    { "Oran",       "Move +5%, melee cooldown -5%", { I_DAGGER, I_TWINSWORD, I_SLICER, -1 },  RGB(250, 150, 40) },
    { "Yellowboze", "Meseta +25%, all damage +3%",  { -1, -1, -1, -1 },                       RGB(240, 220, 50) },
    { "Whitill",    "Technique area +8%",           { I_GIFOIE, I_RAFOIE, I_MEGID, -1 },     RGB(235, 235, 235) },
};
// units that evolve each ID's lean items get CFG_SECID_UNIT_W more offer weight (0.9.32; Yellowboze: its rolled leans).
// Luck left out for Greenill, Purplenum and Whitill (user).
#define UB(u) (1 << (u))
const u16 g_secid_units[NUM_SECID] = {
    UB(U_POWER) | UB(U_BATTLE),            // Viridia
    UB(U_MAG) | UB(U_ARMS),                // Greenill
    UB(U_POWER) | UB(U_BATTLE),            // Skyly
    UB(U_TP) | UB(U_TECHNIQUE),            // Bluefull
    UB(U_POWER) | UB(U_ARMS),              // Purplenum
    UB(U_HP) | UB(U_MIND),                 // Pinkal
    UB(U_ARMS) | UB(U_LUCK),               // Redria
    UB(U_LEGS) | UB(U_LUCK),               // Oran
    0,                                     // Yellowboze
    UB(U_TP) | UB(U_MIND),                 // Whitill
};
int secid_effective(int cls, int secid)
{
    if (g_classes[cls].android && (secid == SID_BLUEFULL || secid == SID_PINKAL || secid == SID_WHITILL)) return SID_YELLOWBOZE;
    return secid;
}

const EnemyDef g_enemies[NUM_ENEMIES] = {
    // name              ult name          sprite        hp    dmg  speed rad  exp  behaviour     color                boss
    { "Booma",           "Bartle",         "booma",      22,   8,   52,  14,  1,   B_CHASE,      RGB(140, 90, 60),    0 },
    { "Gobooma",         "Barble",         "gobooma",    45,   10,  56,  15,  2,   B_CHASE,      RGB(70, 120, 60),    0 },
    { "Gigobooma",       "Tollaw",         "gigobooma",  90,   14,  58,  17,  4,   B_CHASE,      RGB(110, 60, 120),   0 },
    { "Rag Rappy",       "El Rappy",       "rappy",      16,   6,   70,  11,  2,   B_RAPPY,      RGB(240, 220, 60),   0 },
    { "Al Rappy",        "Pal Rappy",      "alrappy",    60,   0,   95,  12,  25,  B_RAPPY_RARE, RGB(120, 200, 255),  0 },
    { "Monest",          "Mothvist",       "monest",     220,  0,   0,   26,  10,  B_SPAWNER,    RGB(120, 100, 70),   0 },
    { "Mothmant",        "Mothvert",       "mothmant",   6,    5,   105, 8,   0.5f,B_FLYER,      RGB(150, 140, 200),  0 },
    { "Savage Wolf",     "Gulgus",         "wolf",       20,   10,  92,  13,  2,   B_WOLF,       RGB(150, 150, 160),  0 },
    { "Barbarous Wolf",  "Gulgus-Gue",     "barbwolf",   45,   14,  96, 14,  4,   B_WOLF,       RGB(120, 110, 140),  0 },
    { "Hildebear",       "Hildelt",        "hildebear",  420,  22,  42,  28,  25,  B_HILDE,      RGB(200, 160, 110),  0 },
    { "Hildeblue",       "Hildetorr",      "hildeblue",  700,  26,  48,  28,  80,  B_HILDE,      RGB(90, 140, 230),   0 },
    { "Dragon",          "Sil Dragon",     "dragon",     190000,30,  70,  85,  500, B_DRAGON,     RGB(180, 60, 50),    1 },
    // Cave (2026-12-11): each on the Forest tier it replaces (shark = Booma line, lily = Monest's spot, Grass
    // Assassin = Hildebear, Nano Dragon = the fast mid-game threat, slime = wolf tier), so the locked balance holds
    { "Evil Shark",      "Vulmer",         "evilshark",  24,   8,   54,  14,  1,   B_SHARK,      RGB(90, 120, 150),   0 },
    { "Pal Shark",       "Govulmer",       "palshark",   46,   10,  58,  15,  2,   B_SHARK,      RGB(150, 110, 70),   0 },
    { "Guil Shark",      "Melqueek",       "guilshark",  92,   14,  60,  17,  4,   B_SHARK,      RGB(70, 140, 90),    0 },
    { "Poison Lily",     "Ob Lily",        "poisonlily", 34,   7,   0,   13,  3,   B_LILY,       RGB(200, 90, 170),   0 },
    { "Nar Lily",        "Mil Lily",       "narlily",    90,   7,   0,   13,  25,  B_LILY,       RGB(240, 220, 120),  0 },
    { "Grass Assassin",  "Crimson Assassin","grassassassin",420,22, 42,  26,  25,  B_GRASS,      RGB(110, 170, 80),   0 },
    { "Nano Dragon",     "Nano Dragon",    "nanodragon", 20,   8,   88,  13,  2,   B_NANO,       RGB(220, 130, 60),   0 },
    { "Pofuilly Slime",  "Pofuilly Slime", "pofuilly",   18,   6,   62,  12,  2,   B_SLIME,       RGB(170, 80, 200),   0 },
    { "Pouilly Slime",   "Pouilly Slime",  "pouilly",    60,   0,   90,  14,  25,  B_RAPPY_RARE, RGB(230, 70, 70),    0 },
    { "Pan Arms",        "Pan Arms",       "panarms",    300,  18,  46,  24,  12,  B_PANARMS,    RGB(150, 150, 120),  0 },
    { "Migium",          "Migium",         "migium",     120,  14,  80,  16,  6,   B_CHASE,      RGB(200, 90, 70),    0 },
    { "Hidoom",          "Hidoom",         "hidoom",     120,  16,  72,  16,  6,   B_CHASE,      RGB(80, 120, 200),   0 },
    { "De Rol Le",       "Dal Ra Lie",     "derolle",    272000,28,  0,   70,  500, B_DEROLLE,    RGB(170, 90, 160),   1 },
    // Mine (0.8.0, 2026-12-14): as the Cave, each on the Forest tier it replaces (Dubchic = Booma, Gillchic = Gobooma
    // + Barbarous Wolf, Canane = Gigobooma, Sinow Beat = Rappy + Savage Wolf, Canadine = Mothmant, Dubswitch = Monest,
    // Garanz = Hildebear, Sinow Gold = the red-box rare). Behaviours 2026-12-14: Dubswitch revives Dubchics, Garanz fires
// homing missiles, Sinow Beat cloaks + blinks + lunges, Gillchic aims a laser, Canane leads a Canadine ring (game.c).
    { "Dubchic",         "Dubchic",        "dubchic",    22,   8,   52,  14,  1,   B_CHASE,      RGB(170, 130, 100),  0 },
    { "Gillchic",        "Gillchic",       "gillchic",   45,   10,  56,  15,  2,   B_GILLCHIC,      RGB(120, 130, 150),  0 },
    { "Canane",          "Canune",         "canane",     90,   14,  58,  17,  4,   B_FLYER,       RGB(230, 230, 240),  0 },
    { "Canadine",        "Canabin",        "canadine",   6,    5,   105, 8,   0.5f,B_FLYER,      RGB(200, 60, 50),    0 },
    { "Sinow Beat",      "Sinow Blue",     "sinowbeat",  20,   10,  91,  13,  2,   B_SINOW,      RGB(90, 80, 200),    0 },
    { "Garanz",          "Baranz",         "garanz",     420,  22,  42,  28,  25,  B_GARANZ,      RGB(60, 150, 70),    0 },
    { "Vol Opt",         "Vol Opt ver.2",  "volopt",     208000,28,  0,   80,  500, B_VOLOPT,     RGB(200, 60, 50),    1 },   // phase 2's HP (phase 1 = 3 Monitors)
    { "Sinow Gold",      "Sinow Red",      "sinowgold",  60,   0,   76,  13,  25,  B_RAPPY_RARE, RGB(230, 190, 60),   0 },
    { "Dubswitch",       "Dubswitch",      "dubswitch",  180,  0,   0,   14,  10,  B_SWITCH,    RGB(160, 110, 90),   0 },
    { "Monitor",         "Monitor",        "vomonitor",  34000,0,   0,   62,  0,   B_VOPART,     RGB(255, 80, 70),    0 },   // Vol Opt phase 1: hittable while his face is on it
    { "Pillar",          "Pillar",         "vopillar",   5500, 0,   0,   26,  0,   B_VOPART,     RGB(255, 90, 80),    0 },   // Vol Opt phase 1: the red one (shocks you unless broken)
    // Ruins (0.9.0, 2026-12-15): on the Forest tiers again (Dimenian = Booma, Claw = Savage Wolf, Delsaber = Gobooma,
    // So Dimenian = Gigobooma, Dark Gunner = Barbarous Wolf (ranged), Bulclaw = Monest (spawns Claws), Dark Belra = Hildebear,
    // Chaos Sorcerer + Chaos Bringer = elite events, La Dimenian = the red-box rare (user). Behaviours 2026-12-15:
    // Delsaber leaps onto a marked spot, Dark Belra fires its fists, Chaos Sorcerer casts Foie / Barta (chills you) / Zonde
    // and teleports away, Chaos Bringer charges down a red lane, Dark Gunner fires 3-shot bursts, Bulclaw walks and sends Claws.
    { "Dimenian",        "Arlan",          "dimenian",   24,   8,   52,  14,  1,   B_CHASE,      RGB(90, 140, 90),    0 },
    { "So Dimenian",     "Del-D",          "sodimenian", 95,   14,  58,  17,  4,   B_CHASE,      RGB(150, 90, 200),   0 },
    { "Claw",            "Claw",           "claw",       20,   10,  95, 12,  2,   B_WOLF,       RGB(200, 200, 210),  0 },
    { "Delsaber",        "Delsaber",       "delsaber",   50,   12,  60,  15,  3,   B_DELSABER,       RGB(120, 140, 200),  0 },
    { "Chaos Sorcerer",  "Gran Sorcerer",  "chaossorcerer",140,12, 46,  16,  8,   B_SORCERER,   RGB(170, 70, 220),   0 },
    { "Dark Belra",      "Dark Belra",     "darkbelra",  440,  22,  40,  28,  25,  B_BELRA,      RGB(170, 140, 70),   0 },
    { "Chaos Bringer",   "Dark Bringer",   "chaosbringer",740, 26,  50,  30,  80,  B_BRINGER,      RGB(90, 80, 180),    0 },
    { "Dark Gunner",     "Death Gunner",   "darkgunner", 60,   12,  48,  15,  4,   B_GILLCHIC,   RGB(60, 120, 160),   0 },
    { "Darvant",         "Ultimate Darvant","darvant",   15,   8,   105, 12,  1,   B_CHASE,      RGB(220, 220, 230),  0 },
    { "Dark Falz",       "Dark Falz",      "falz1",      200000,30, 0,   90,  500, B_FALZ,       RGB(170, 60, 60),    1 },   // form 1 (phase 3 of the fight, game.c fz_update)
    { "La Dimenian",     "Merlan",         "ladimenian", 45,   0,   90,  14,  25,  B_RAPPY_RARE, RGB(200, 80, 220),   0 },
    { "Bulclaw",         "Bulclaw",        "bulclaw",    240,  16,  28,  26,  10,  B_SPAWNER,    RGB(190, 190, 200),  0 },
    { "Dark Falz",       "Dark Falz",      "falz2",      250000,34, 0,   90,  0,   B_FALZ,       RGB(120, 220, 200),  1 },   // form 2 (phase 4): circles outside the rim
    { "Dark Falz",       "Dark Falz",      "falz3_wait", CFG_FZ5_HP,36, 0, 90, 0,   B_FALZ,       RGB(220, 200, 255),  1 },   // form 3 (Ultimate phase 5): in the glyph circle, game.c FZ_P5
};

// Forest: what spawns when (seconds). Rate = spawns per second, cap = max alive.
static const WaveDef s_forest_waves[] = {
    { 0,   60,  { E_BOOMA, -1, -1, -1 },                          1.0f, 30 },
    { 60,  150, { E_BOOMA, E_RAPPY, -1, -1 },                     2.0f, 70 },
    { 150, 240, { E_BOOMA, E_GOBOOMA, E_RAPPY, -1 },              2.8f, 100 },
    { 240, 360, { E_SAVAGE_WOLF, E_GOBOOMA, E_RAPPY, -1 },        3.5f, 130 },
    { 360, 480, { E_GOBOOMA, E_SAVAGE_WOLF, E_BOOMA, E_RAPPY },   4.5f, 160 },
    { 480, 600, { E_GIGOBOOMA, E_BARBAROUS_WOLF, E_GOBOOMA, -1 }, 5.5f, 200 },
    { 600, 720, { E_GIGOBOOMA, E_BARBAROUS_WOLF, E_SAVAGE_WOLF, E_RAPPY }, 6.5f, 240 },
    { 720, 900, { E_GIGOBOOMA, E_BARBAROUS_WOLF, E_GOBOOMA, E_SAVAGE_WOLF }, 8.0f, 300 },
};
static const EventDef s_forest_events[] = {
    { 90,  E_MONEST,         1, EV_SINGLE },
    { 120, E_BOOMA,          24, EV_WALL },     // refine 2026-12-18: the new patterns mixed in (same counts)
    { 200, E_MONEST,         2, EV_SINGLE },
    { 270, E_SAVAGE_WOLF,    8, EV_PACK },
    { 300, E_HILDEBEAR,      1, EV_SINGLE },
    { 330, E_RAPPY,          14, EV_PACK },     // Rappy rush (blue birds 4x likelier)
    { 360, E_MOTHMANT,       40, EV_RING },
    { 420, E_MONEST,         3, EV_SINGLE },
    { 450, E_MOTHMANT,       11, EV_CROSS },    // 2 x 11 (was one line of 22)
    { 480, E_HILDEBEAR,      2, EV_SINGLE },
    { 540, E_BARBAROUS_WOLF, 10, EV_PACK },
    { 600, E_GOBOOMA,        40, EV_WALL },
    { 660, E_HILDEBEAR,      3, EV_SINGLE },
    { 720, E_MOTHMANT,       60, EV_RING },
    { 750, E_MOTHMANT,       15, EV_CROSS },
    { 780, E_MONEST,         4, EV_GARDEN },
    { 840, E_GIGOBOOMA,      50, EV_RING },
    { 870, E_MOTHMANT,       36, EV_LINE },
    { 900, E_DRAGON,         1, EV_BOSS },
};

// Cave: the Forest's timing, rates and caps, its enemies swapped for their Cave counterparts
static const WaveDef s_cave_waves[] = {
    { 0,   60,  { E_EVIL_SHARK, -1, -1, -1 },                                1.0f, 30 },
    { 60,  150, { E_EVIL_SHARK, E_POFUILLY, -1, -1 },                        2.0f, 70 },
    { 150, 240, { E_EVIL_SHARK, E_PAL_SHARK, E_POFUILLY, E_NANO_DRAGON },               2.8f, 100 },
    { 240, 360, { E_NANO_DRAGON, E_PAL_SHARK, E_POFUILLY, -1 },              3.5f, 130 },
    { 360, 480, { E_PAL_SHARK, E_NANO_DRAGON, E_EVIL_SHARK, E_POFUILLY },    4.5f, 160 },
    { 480, 600, { E_GUIL_SHARK, E_NANO_DRAGON, E_PAL_SHARK, -1 },            5.5f, 200 },
    { 600, 720, { E_GUIL_SHARK, E_NANO_DRAGON, E_POFUILLY, E_PAL_SHARK },    6.5f, 240 },
    { 720, 900, { E_GUIL_SHARK, E_NANO_DRAGON, E_PAL_SHARK, E_POFUILLY },    8.0f, 300 },
};
static const EventDef s_cave_events[] = {
    { 90,  E_POISON_LILY,    3, EV_SINGLE },
    { 120, E_EVIL_SHARK,     24, EV_WALL },
    { 200, E_POISON_LILY,    4, EV_SINGLE },
    { 270, E_POFUILLY,       8, EV_PACK },
    { 300, E_GRASS_ASSASSIN, 1, EV_SINGLE },
    { 360, E_NANO_DRAGON,    16, EV_RING },
    { 420, E_POISON_LILY,    5, EV_GARDEN },    // lily garden around you
    { 450, E_NANO_DRAGON,    5, EV_CROSS },
    { 480, E_PAN_ARMS,       2, EV_SINGLE },
    { 540, E_POFUILLY,       10, EV_PACK },
    { 600, E_PAL_SHARK,      40, EV_WALL },
    { 660, E_GRASS_ASSASSIN, 3, EV_SINGLE },
    { 720, E_NANO_DRAGON,    24, EV_RING },
    { 750, E_NANO_DRAGON,    7, EV_CROSS },
    { 780, E_PAN_ARMS,       3, EV_SINGLE },
    { 840, E_GUIL_SHARK,     50, EV_RING },
    { 870, E_POISON_LILY,    6, EV_GARDEN },
    { 900, E_DEROLLE,        1, EV_BOSS },
};

// Mine (0.8.0): the Forest's timing, rates and caps again, with the Mine's machines
static const WaveDef s_mine_waves[] = {
    { 0,   60,  { E_DUBCHIC, -1, -1, -1 },                                1.0f, 30 },
    { 60,  150, { E_DUBCHIC, E_DUBCHIC, E_CANADINE, -1 },                      2.0f, 70 },
    { 150, 240, { E_DUBCHIC, E_DUBCHIC, E_CANADINE, -1 },              2.8f, 100 },
    { 240, 360, { E_DUBCHIC, E_DUBCHIC, E_GILLCHIC, E_SINOW_BEAT },              3.5f, 130 },
    { 360, 480, { E_GILLCHIC, E_SINOW_BEAT, E_DUBCHIC, E_SINOW_BEAT },    4.5f, 160 },
    { 480, 600, { E_CANANE, E_SINOW_BEAT, E_GILLCHIC, -1 },               5.5f, 200 },
    { 600, 720, { E_CANANE, E_SINOW_BEAT, E_GILLCHIC, E_DUBCHIC },        6.5f, 240 },
    { 720, 900, { E_CANANE, E_SINOW_BEAT, E_GILLCHIC, E_SINOW_BEAT },     8.0f, 300 },
};
static const EventDef s_mine_events[] = {
    { 90,  E_DUBSWITCH,      1, EV_SINGLE },
    { 120, E_DUBCHIC,        24, EV_WALL },
    { 200, E_DUBSWITCH,      2, EV_SINGLE },
    { 270, E_SINOW_BEAT,     5, EV_PACK },
    { 300, E_GARANZ,         1, EV_SINGLE },
    { 360, E_CANADINE,       40, EV_RING },
    { 420, E_DUBSWITCH,      3, EV_GARDEN },
    { 450, E_CANADINE,       11, EV_CROSS },
    { 480, E_GARANZ,         2, EV_SINGLE },
    { 540, E_SINOW_BEAT,     10, EV_PACK },
    { 600, E_GILLCHIC,       40, EV_WALL },
    { 660, E_GARANZ,         3, EV_SINGLE },
    { 690, E_GILLCHIC,       6, EV_GARDEN },    // firing squad (new)
    { 720, E_CANADINE,       60, EV_RING },
    { 750, E_CANADINE,       15, EV_CROSS },
    { 780, E_DUBSWITCH,      4, EV_SINGLE },
    { 840, E_CANANE,         50, EV_RING },
    { 870, E_CANADINE,       36, EV_LINE },
    { 900, E_VOLOPT,         1, EV_BOSS },
};

// Ruins (0.9.0): the Forest's timing, rates and caps again, with the Ruins' horrors
static const WaveDef s_ruins_waves[] = {
    { 0,   60,  { E_DIMENIAN, -1, -1, -1 },                               1.0f, 30 },
    { 60,  150, { E_DIMENIAN, -1, -1, -1 },                           2.0f, 70 },
    { 150, 240, { E_DIMENIAN, -1, -1, -1 },                   2.8f, 100 },
    { 240, 360, { E_DIMENIAN, E_DIMENIAN, E_DELSABER, E_CLAW },                   3.5f, 130 },
    { 360, 480, { E_DELSABER, E_CLAW, E_DIMENIAN, E_DARK_GUNNER },        4.5f, 160 },
    { 480, 600, { E_SO_DIMENIAN, E_DARK_GUNNER, E_DELSABER, -1 },         5.5f, 200 },
    { 600, 720, { E_SO_DIMENIAN, E_CLAW, E_DARK_GUNNER, E_DELSABER },     6.5f, 240 },
    { 720, 900, { E_SO_DIMENIAN, E_CLAW, E_DARK_GUNNER, E_CLAW },         8.0f, 300 },
};
static const EventDef s_ruins_events[] = {
        { 120, E_DIMENIAN,       24, EV_WALL },
    { 210, E_BULCLAW,        1, EV_SINGLE },
    { 270, E_CLAW,           5, EV_PACK },
    { 300, E_DARK_BELRA,     1, EV_SINGLE },
    { 360, E_CLAW,           40, EV_RING },
    { 420, E_CHAOS_SORCERER, 2, EV_SINGLE },
    { 450, E_CLAW,           22, EV_LINE },
    { 480, E_DARK_BELRA,     2, EV_SINGLE },
    { 510, E_DARK_GUNNER,    6, EV_GARDEN },    // firing squad (new)
    { 540, E_DELSABER,       10, EV_PACK },
    { 600, E_SO_DIMENIAN,    40, EV_WALL },
    { 660, E_CHAOS_BRINGER,  1, EV_SINGLE },
    { 690, E_CHAOS_SORCERER, 3, EV_SINGLE },
    { 720, E_CLAW,           60, EV_RING },
    { 750, E_CLAW,           30, EV_LINE },
    { 780, E_BULCLAW,        4, EV_GARDEN },
    { 810, E_CHAOS_BRINGER,  2, EV_SINGLE },
    { 840, E_SO_DIMENIAN,    50, EV_RING },
    { 870, E_CLAW,           36, EV_LINE },
    { 900, E_DARK_FALZ,      1, EV_BOSS },
};

// Ultimate late game (ULTIMATE_PLAN.md Task 2, user-approved 2026-12-20): 15:00 -> the portal. Two rows per stage = the
// 720-900 row's types at rate x1.15, then x1.3 from the midpoint (cap 300), plus new events; the EV_BOSS sits at the
// Ultimate portal time (18:00, Ruins 20:00)
static const WaveDef s_forest_ult_waves[] = {
    { 900,  990, { E_GIGOBOOMA, E_BARBAROUS_WOLF, E_GOBOOMA, E_SAVAGE_WOLF }, 9.2f, 300 },
    { 990, 1080, { E_GIGOBOOMA, E_BARBAROUS_WOLF, E_GOBOOMA, E_SAVAGE_WOLF }, 10.4f, 300 },
};
static const EventDef s_forest_ult_events[] = {
    { 930,  E_HILDEBEAR,      2, EV_SINGLE },
    { 1000, E_GIGOBOOMA,      60, EV_RING },
    { 1050, E_BARBAROUS_WOLF, 30, EV_WALL },
    { 1080, E_DRAGON,         1, EV_BOSS },
};
static const WaveDef s_cave_ult_waves[] = {
    { 900,  990, { E_GUIL_SHARK, E_NANO_DRAGON, E_PAL_SHARK, E_POFUILLY },    9.2f, 300 },
    { 990, 1080, { E_GUIL_SHARK, E_NANO_DRAGON, E_PAL_SHARK, E_POFUILLY },    10.4f, 300 },
};
static const EventDef s_cave_ult_events[] = {
    { 930,  E_GRASS_ASSASSIN, 2, EV_SINGLE },
    { 1000, E_GUIL_SHARK,     50, EV_RING },
    { 1080, E_DEROLLE,        1, EV_BOSS },
};
static const WaveDef s_mine_ult_waves[] = {
    { 900,  990, { E_CANANE, E_SINOW_BEAT, E_GILLCHIC, E_SINOW_BEAT },     9.2f, 300 },
    { 990, 1080, { E_CANANE, E_SINOW_BEAT, E_GILLCHIC, E_SINOW_BEAT },     10.4f, 300 },
};
static const EventDef s_mine_ult_events[] = {
    { 930,  E_GARANZ,         2, EV_SINGLE },
    { 1000, E_SINOW_BEAT,     40, EV_WALL },
    { 1080, E_VOLOPT,         1, EV_BOSS },
};
static const WaveDef s_ruins_ult_waves[] = {
    { 900,  1050, { E_SO_DIMENIAN, E_CLAW, E_DARK_GUNNER, E_CLAW },         9.2f, 300 },
    { 1050, 1200, { E_SO_DIMENIAN, E_CLAW, E_DARK_GUNNER, E_CLAW },         10.4f, 300 },
};
static const EventDef s_ruins_ult_events[] = {
    { 930,  E_DARK_BELRA,     2, EV_SINGLE },
    { 1020, E_SO_DIMENIAN,    50, EV_RING },
    { 1110, E_CHAOS_BRINGER,  2, EV_SINGLE },
    { 1200, E_DARK_FALZ,      1, EV_BOSS },
};
#define ULT_TABLES(st) s_##st##_ult_waves, ARRAY_LEN(s_##st##_ult_waves), s_##st##_ult_events, ARRAY_LEN(s_##st##_ult_events)
const AreaDef g_areas[NUM_AREAS] = {
    { "Forest", s_forest_waves, ARRAY_LEN(s_forest_waves), s_forest_events, ARRAY_LEN(s_forest_events), ULT_TABLES(forest), E_DRAGON, "forest.adx", "dragon.adx" },
    { "Cave",   s_cave_waves,   ARRAY_LEN(s_cave_waves),   s_cave_events,   ARRAY_LEN(s_cave_events), ULT_TABLES(cave), E_DEROLLE, "cave.adx", "derolle.adx" },
    { "Mine",   s_mine_waves,   ARRAY_LEN(s_mine_waves),   s_mine_events,   ARRAY_LEN(s_mine_events), ULT_TABLES(mine), E_VOLOPT,  "mine.adx", "volopt.adx" },
    { "Ruins",  s_ruins_waves,  ARRAY_LEN(s_ruins_waves),  s_ruins_events,  ARRAY_LEN(s_ruins_events), ULT_TABLES(ruins), E_DARK_FALZ, "ruins.adx", "falz.adx" },   // ruins = R_B.adx, falz = dark1.adx (falz2.adx = dark2 for form 2)
};

const char *g_diff_names[NUM_DIFF] = { "Normal", "Hard", "Very Hard", "Ultimate" };
const float g_diff_hp[NUM_DIFF] = CFG_DIFF_HP;   // raised 2026-12-05 with the class role bonuses (bot clears ~50% on Normal)
const float g_diff_boss_hp[NUM_DIFF] = CFG_DIFF_BOSS_HP;
const float g_diff_dmg[NUM_DIFF] = CFG_DIFF_DMG;
const float g_diff_boss_dmg[NUM_DIFF] = CFG_DIFF_BOSS_DMG;
const float g_diff_reward[NUM_DIFF] = CFG_DIFF_REWARD;

const MatDef g_mats[NUM_MATS] = {   // save order (MAT_*); the menus use g_mat_order
    // per-use effect: CFG_MAT_* in config.h (keep the text in step)
    { "Power Material",   "+5% damage",            300, 10 },
    { "Mind Material",    "+5% technique damage",  300, 10 },
    { "HP Material",      "+8 max HP",             250, 10 },
    { "Defense Material", "-2.5% damage taken",    400, 10 },
    { "Evade Material",   "+2.5% dodge",           350, 10 },
    { "Luck Material",    "+2% crit and rare",     400, 10 },
    { "TP Material",      "+2% area",              300, 10 },
};
const uint8_t g_mat_order[NUM_MATS] = { MAT_HP, MAT_TP, MAT_POWER, MAT_MIND, MAT_DEF, MAT_EVADE, MAT_LUCK };

// Materials are bought per character; price = base x CFG_MAT_COST_MULT x CFG_MAT_COST_GROWTH^uses (config.h).
// Mind Material raises trap damage for androids (they have no techniques; user 2026-12-09)
const char *mat_desc(int mat, int android) { return mat == MAT_MIND && android ? "+5% trap damage" : g_mats[mat].desc; }

// the summed effect of lv uses ("+12% damage"); per-use numbers as in recompute() (game.c)
void mat_total_text(int mat, int android, int lv, char *buf, int n)
{
    switch (mat) {
    case MAT_POWER: snprintf(buf, n, "+%s%% damage", dec_text(100 * CFG_MAT_POWER * lv, 2, 1)); break;
    case MAT_MIND:  snprintf(buf, n, android ? "+%s%% trap damage" : "+%s%% technique damage", dec_text(100 * CFG_MAT_MIND * lv, 2, 1)); break;
    case MAT_HP:    snprintf(buf, n, "+%d max HP", CFG_MAT_HP * lv); break;
    case MAT_DEF:   snprintf(buf, n, "-%s%% damage taken", dec_text(100 * CFG_MAT_DEF * lv, 2, 1)); break;
    case MAT_EVADE: snprintf(buf, n, "+%s%% dodge", dec_text(100 * CFG_MAT_EVADE * lv, 2, 1)); break;
    case MAT_LUCK:  snprintf(buf, n, "+%s%% crit and rare", dec_text(100 * CFG_MAT_LUCK * lv, 2, 1)); break;
    case MAT_TP:    snprintf(buf, n, "+%s%% area", dec_text(100 * CFG_MAT_TP * lv, 2, 1)); break;
    default: buf[0] = 0;
    }
}

u32 mat_cost(int mat, int have)
{
    return (u32)(g_mats[mat].cost * CFG_MAT_COST_MULT * powf(CFG_MAT_COST_GROWTH, (float)have) + 0.5f);
}

// role bonuses (user 2026-12-12): Hunters +20% melee area, Rangers guns fire 15% faster, Forces +15% technique damage.
// Only the Force's is damage (role_bonus); the area / cooldown ones are applied in recompute() (game.c).
float role_bonus(int cls, int kind) { return class_role(cls) == ROLE_FORCE && kind == K_TECH ? 1.15f : 1; }
int role_kind(int cls) { static const int k[3] = { K_WEAPON, K_GUN, K_TECH }; return k[class_role(cls)]; }
const char *role_text(int cls)
{
    static const char *t[3] = { "Hunter: melee weapon area +20%", "Ranger: guns fire 15% faster", "Force: techniques +15% damage" };
    return t[class_role(cls)];
}

int exp_to_next(int level)
{
    static const int c[6] = CFG_EXP_CURVE;
    if (level < 20) return c[0] + (level - 1) * c[1];
    if (level < 40) return c[2] + (level - 20) * c[3];
    return c[4] + (level - 40) * c[5];
}

// level tier: 0 white, 1 green (past half way: items Lv5+, units Lv3+), 2 yellow (max), 3 red (evolved / rare).
// Names, icon rims (icons.js bakes one icon per tier) and HUD slot borders all use it.
int rarity_tier(int lv, int max, int evo)
{
    if (evo) return 3;
    if (lv >= max) return 2;
    if (lv * 2 > max) return 1;
    return 0;
}
u32 tier_color(int tier)
{
    static const u32 c[4] = { COL_TIER_WHITE, COL_TIER_GREEN, COL_TIER_YELLOW, COL_TIER_RED };
    return c[tier & 3];
}
u32 rarity_color(int lv, int max, int evo) { return tier_color(rarity_tier(lv, max, evo)); }

// ------------------------------------------------------------------ MAGs
// Forms: the plain Mag (one per MAG, tinted by PSO's mag color table), then the evolutions. Placement as in
// PSO: behind and above your right shoulder; Sato bobs above your head, Bhirava sits on the left, the big
// winged finals hang a little further back.
enum { F_MAG, F_VARUNA, F_KALKI, F_VRITRA, F_ILA, F_YAKSA, F_RUDRA, F_MARUTAH, F_APSARAS, F_KAMA,
       F_SATO, F_SONITI, F_BHIRAVA, F_PITRI, F_SAVITRI, F_RATI, NUM_MAG_FORMS };
const MagForm g_mag_forms[NUM_MAG_FORMS] = {
    //  name       key  (placement: src/mag_place.h)
    { "Mag",     "base" },
    { "Varuna",  "varuna" },
    { "Kalki",   "kalki" },
    { "Vritra",  "vritra" },
    { "Ila",     "ila" },
    { "Yaksa",   "yaksa" },
    { "Rudra",   "rudra" },
    { "Marutah", "marutah" },
    { "Apsaras", "apsaras" },
    { "Kama",    "kama" },
    { "Sato",    "sato" },
    { "Soniti",  "soniti" },
    { "Bhirava", "bhirava" },
    { "Pitri",   "pitri" },
    { "Savitri", "savitri" },
    { "Rati",    "rati" },
};

const int g_mag_evo_lv[MAG_STAGES] = CFG_MAG_EVO_LV;
const char *g_mag_stat_names[NUM_MAG_STATS] = { "DEF", "POW", "DEX", "MIND" };

const MagDef g_mags[NUM_MAGS] = {
    //  PB          DEF POW DEX MIND    Lv1    Lv10      Lv50       Lv100
    { PB_FARLLA, {  25,  60, 0, 15 }, { F_MAG, F_VARUNA, F_KAMA,     F_RATI } },
    { PB_ESTLLA, {  20, 55, 25,  0 }, { F_MAG, F_KALKI,  F_YAKSA,   F_SONITI } },
    { PB_GOLLA,  {  15, 20, 65,  0 }, { F_MAG, F_VARUNA, F_RUDRA,   F_BHIRAVA } },
    { PB_PILLA,  {  25, 0, 50,  25 }, { F_MAG, F_KALKI,  F_MARUTAH, F_PITRI } },
    { PB_LEILLA, {  10,  0, 35, 55 }, { F_MAG, F_VRITRA, F_APSARAS, F_SAVITRI } },
    { PB_MYLLA,  {  5,  25, 0, 70 }, { F_MAG, F_VRITRA, F_ILA,     F_SATO } },
};

// EXP from level L to L+1 = MAG_EXP_STEP * L, so the total that reaches level L is STEP * L(L-1)/2
u32 mag_exp_at(int level) { return (u32)MAG_EXP_STEP * (u32)level * (u32)(level - 1) / 2; }
int mag_level(u32 exp)
{
    int lv = 1;
    while (lv < MAG_MAX_LV && exp >= mag_exp_at(lv + 1)) lv++;
    return lv;
}
int mag_stage(int level) { int s = 0; while (s + 1 < MAG_STAGES && level >= g_mag_evo_lv[s + 1]) s++; return s; }
int mag_form(int mag, int level) { return g_mags[mag].forms[mag_stage(level)]; }
// Photon Blasts: every MAG learns all six, one per CFG_MAG_PB_LV milestone, in its own order (edit freely;
// keep each row a permutation, its own PB first). Rows follow g_mags (by their own PB).
const int g_mag_pb_lv[NUM_PB] = CFG_MAG_PB_LV;
const u8 g_mag_pb_order[NUM_MAGS][NUM_PB] = {
    //  Lv10       Lv35       Lv50       Lv60       Lv75       Lv100
    { PB_FARLLA, PB_LEILLA, PB_GOLLA,  PB_PILLA,  PB_ESTLLA, PB_MYLLA  },   // DEF / POW
    { PB_ESTLLA, PB_PILLA,  PB_GOLLA,  PB_MYLLA,  PB_FARLLA, PB_LEILLA },   // POW / DEX
    { PB_GOLLA,  PB_ESTLLA, PB_PILLA,  PB_FARLLA, PB_MYLLA,  PB_LEILLA },   // DEX
    { PB_PILLA,  PB_MYLLA,  PB_ESTLLA, PB_GOLLA,  PB_LEILLA, PB_FARLLA },   // DEX / MIND / DEF
    { PB_LEILLA, PB_FARLLA, PB_MYLLA,  PB_ESTLLA, PB_PILLA,  PB_GOLLA  },   // MIND / DEX
    { PB_MYLLA,  PB_ESTLLA, PB_LEILLA, PB_PILLA,  PB_GOLLA,  PB_FARLLA },   // MIND
};
int mag_pb_count(int level) { int n = 0; while (n < NUM_PB && level >= g_mag_pb_lv[n]) n++; return n; }
int mag_pb_unlock_lv(int mag, int pb)
{
    for (int k = 0; k < NUM_PB; k++) if (g_mag_pb_order[mag][k] == pb) return g_mag_pb_lv[k];
    return 9999;
}
int mag_pb_known(int mag, int level, int pb) { return level >= mag_pb_unlock_lv(mag, pb); }
// run options per MAG level (config.h)
static const u8 s_mag_unl[NUM_MAGS][UNL_SKIP][UNL_MAX] = CFG_MAG_UNLOCKS;
const char *const g_unl_names[NUM_UNL] = { "Reroll", "Rare reroll", "Banish", "Skip" };
int mag_unlock_lv(int mag, int unl, int k)
{
    if (unl == UNL_SKIP) return k == 0 ? CFG_MAG_SKIP_LV : 0;
    return k >= 0 && k < UNL_MAX ? s_mag_unl[mag][unl][k] : 0;
}
int mag_unlock(int mag, int level, int unl)
{
    int n = 0;
    for (int k = 0; k < UNL_MAX; k++) { int l = mag_unlock_lv(mag, unl, k); n += l && level >= l; }
    return n;
}
int mag_unlock_next(int mag, int level, int *unl)
{
    int best = 0;
    for (int u = 0; u < NUM_UNL; u++) for (int k = 0; k < UNL_MAX; k++) {
        int l = mag_unlock_lv(mag, u, k);
        if (l > level && (!best || l < best)) { best = l; *unl = u; }
    }
    return best;
}
u32 mag_name_color(int level)
{
    static const int t[3] = CFG_MAG_TIER_LV;
    return tier_color(level >= t[2] ? 3 : level >= t[1] ? 2 : level >= t[0] ? 1 : 0);
}
void mag_fav_stats(int mag, int out[2])
{
    const u8 *r = g_mags[mag].ratio;
    out[0] = 0; for (int s = 1; s < NUM_MAG_STATS; s++) if (r[s] > r[out[0]]) out[0] = s;
    out[1] = out[0] ? 0 : 1; for (int s = 0; s < NUM_MAG_STATS; s++) if (s != out[0] && r[s] > r[out[1]]) out[1] = s;
}
int pb_icon(int pb, int large)
{
    static int ids[NUM_PB][2], ready;
    if (!ready) {
        static const char *const key[NUM_PB] = { "farlla", "estlla", "golla", "pilla", "leilla", "mylla" };
        char nm[24];
        for (int p = 0; p < NUM_PB; p++) for (int l = 0; l < 2; l++) { snprintf(nm, sizeof nm, "p_%s_%c", key[p], l ? 'l' : 's'); ids[p][l] = gfx_icon_id(nm); }
        ready = 1;
    }
    return pb >= 0 && pb < NUM_PB ? ids[pb][large ? 1 : 0] : -1;
}
int mag_pb(int mag, int level)
{
    if (mag_pb_count(level) == 0) return -1;
    int sel = g_save.mag_pb_sel[mag] - 1;
    return sel >= 0 && sel < NUM_PB && mag_pb_known(mag, level, sel) ? sel : g_mag_pb_order[mag][0];
}

// stat points = level, split by the ratio (largest remainders get the leftover points)
void mag_stats(int mag, int level, int out[NUM_MAG_STATS])
{
    const u8 *r = g_mags[mag].ratio;
    int left = level, rem[NUM_MAG_STATS];
    for (int s = 0; s < NUM_MAG_STATS; s++) { out[s] = level * r[s] / 100; rem[s] = level * r[s] % 100; left -= out[s]; }
    while (left-- > 0) {
        int best = 0;
        for (int s = 1; s < NUM_MAG_STATS; s++) if (rem[s] > rem[best]) best = s;
        out[best]++; rem[best] = -1;
    }
}

const char *mag_sprite_key(int mag, int level, char *buf, int n)
{
    int f = mag_form(mag, level);
    if (f == F_MAG) snprintf(buf, n, "base"); else snprintf(buf, n, "%s", g_mag_forms[f].key);
    return buf;
}

// ------------------------------------------------------------------ cosmetics
const HairDef g_hair[NUM_HAIR] = {
    { "Own color", 0 },
    { "Black",  RGB(52, 46, 48) },   { "Brown",  RGB(128, 80, 44) },  { "Blonde", RGB(240, 206, 120) },
    { "Red",    RGB(206, 56, 40) },  { "Silver", RGB(196, 204, 218) }, { "White",  RGB(250, 250, 250) },
    { "Blue",   RGB(64, 112, 236) }, { "Green",  RGB(76, 178, 92) },  { "Pink",   RGB(244, 136, 188) },
    { "Purple", RGB(150, 84, 214) },
};
// The looks MAG cells unlock (tools/sprites.js MAG_FORMS renders mag_<key>): the retail cells and the PSSP mod's.
// Where each look floats comes from PSO (src/mag_place.h).
const MagLook g_mag_looks[NUM_MAG_LOOKS] = {
    { "Pitri", "pitri" },       { "Soniti", "soniti" },
    { "Preta", "preta" },       { "Churel", "churel" },
    { "Robochao", "robochao" },  { "Opa-Opa", "opaopa" },
    { "Pian", "pian" },          { "Chao", "chao" },
    { "Chu Chu", "chuchu" },     { "Kapu Kapu", "kapukapu" },
    { "Angel's Wing", "angel" }, { "Devil's Wing", "devil" },
    { "Elenor", "elenor" },     { "Mark III", "mark3" },
    { "Master System", "mastersys" }, { "Genesis", "genesis" },
    { "Sega Saturn", "saturn" }, { "Dreamcast", "dreamcast" },
    { "Hamburger", "hamburger" },
    { "Deva", "deva" },         { "Rati", "rati" },
    { "Savitri", "savitri" },   { "Rukmin", "rukmin" },
    { "Pushan", "pushan" },     { "Diwari", "diwari" },
    { "Sato", "sato" },           { "Bhima", "bhima" },
    { "Nidra", "nidra" },
    { "Rappy", "rappy" },        { "Gael Giel", "gaelgiel" },
    { "Tellusis", "tellusis" },
    { "Panzer's Tail", "panzer" }, { "Devil's Tail", "devtail" },   // hang at your hips like PSO's
};
enum { LK_PITRI, LK_SONITI, LK_PRETA, LK_CHUREL, LK_ROBOCHAO, LK_OPAOPA, LK_PIAN, LK_CHAO, LK_CHUCHU, LK_KAPU,
       LK_ANGEL, LK_DEVIL, LK_ELENOR, LK_MARK3, LK_MS, LK_GENESIS, LK_SATURN, LK_DC, LK_BURGER, LK_DEVA, LK_RATI,
       LK_SAVITRI, LK_RUKMIN, LK_PUSHAN, LK_DIWARI, LK_SATO, LK_BHIMA, LK_NIDRA, LK_RAPPY, LK_GAEL, LK_TELLUSIS, LK_PANZER, LK_DEVTAIL };
const MagCell g_mag_cells[NUM_MAG_CELLS] = {
    { "Cell of MAG 502", LK_PITRI, LK_SONITI },     { "Cell of MAG 213", LK_PRETA, LK_CHUREL },
    { "Parts of RoboChao", LK_ROBOCHAO, -1 },        { "Heart of Opa Opa", LK_OPAOPA, -1 },
    { "Heart of Pian", LK_PIAN, -1 },                { "Heart of Chao", LK_CHAO, -1 },
    { "Heart of Chu Chu", LK_CHUCHU, -1 },           { "Heart of KAPU KAPU", LK_KAPU, -1 },
    { "Heart of Angel", LK_ANGEL, -1 },              { "Heart of Devil", LK_DEVIL, LK_DEVTAIL },
    { "Heart of YN-0117", LK_ELENOR, -1 },           { "Kit of MARK3", LK_MARK3, -1 },
    { "Kit of MASTER SYSTEM", LK_MS, -1 },           { "Kit of GENESIS", LK_GENESIS, -1 },
    { "Kit of SEGA SATURN", LK_SATURN, -1 },         { "Kit of DREAMCAST", LK_DC, -1 },
    { "Kit of Hamburger", LK_BURGER, -1 },           { "Heart of Deva", LK_DEVA, -1 },
    { "Heart of Rati", LK_RATI, -1 },                { "Heart of Savitri", LK_SAVITRI, -1 },
    { "Heart of Rukmin", LK_RUKMIN, -1 },            { "Heart of Pushan", LK_PUSHAN, -1 },
    { "Heart of Diwari", LK_DIWARI, -1 },            { "Heart of Sato", LK_SATO, -1 },
    { "Heart of Bhima", LK_BHIMA, -1 },              { "Heart of Nidra", LK_NIDRA, -1 },
    { "Rappy's Beak", LK_RAPPY, -1 },                { "D-Photon Core", LK_GAEL, -1 },
    { "Dragon Scale", LK_TELLUSIS, -1 },             { "Panther's Spirit", LK_PANZER, -1 },
};
const char *g_mag_color_names[NUM_MAG_COLORS] = { "Red", "Blue", "Yellow", "Green", "Purple", "Black", "White", "Cyan",
    "Brown", "Orange", "Slate blue", "Olive", "Turquoise", "Fuchsia", "Grey", "Cream", "Pink", "Dark green" };
const u8 g_mag_default_color[NUM_MAGS] = { 3, 2, 9, 0, 7, 4 };

int look_unlocked(int look)
{
    for (int c = 0; c < NUM_MAG_CELLS; c++)
        if ((g_save.cells >> c & 1) && (g_mag_cells[c].look == look || g_mag_cells[c].look2 == look)) return 1;
    return 0;
}
int cells_left(void) { int n = 0; for (int c = 0; c < NUM_MAG_CELLS; c++) n += !(g_save.cells >> c & 1); return n; }
int mag_color(int mag) { int c = g_save.mag_col[mag]; return c ? (c - 1) % NUM_MAG_COLORS : g_mag_default_color[mag]; }
static int cur_look(int mag) { int l = g_save.mag_look[mag]; return l && l <= NUM_MAG_LOOKS && look_unlocked(l - 1) ? l - 1 : -1; }
int mag_look_slot(int mag) { return cur_look(mag) + 1; }
_Static_assert(NUM_MAG_LOOKS < MAG_LOOK_SLOTS, "MagRec.look_time: a slot per MAG appearance");
void mag_rec_add(const RunSummary *u, int look)
{
    if (u->mag >= NUM_MAGS) return;
    MagRec *k = &g_save.mag_rec[u->mag];
    k->runs++; k->clears += u->result == RUN_CLEARED;
    k->kills = k->kills + u->kills < k->kills ? 0xFFFFFFFFu : k->kills + u->kills;
    k->pbs += u->pb_casts;
    if (u->cls < NUM_CLASSES) k->cls_time[u->cls] += u->time;
    if (look >= 0 && look < MAG_LOOK_SLOTS) k->look_time[look] += u->time;
}
const char *mag_cur_key(int mag, int level, char *buf, int n)
{
    int l = cur_look(mag);
    if (l >= 0) { snprintf(buf, n, "%s", g_mag_looks[l].key); return buf; }
    return mag_sprite_key(mag, level, buf, n);
}
const char *mag_cur_name(int mag, int level) { int l = cur_look(mag); return l >= 0 ? g_mag_looks[l].name : g_mag_forms[mag_form(mag, level)].name; }
#include "mag_place.h"
const MagPlace *mag_cur_place(int mag, int level)
{
    char key[16]; mag_cur_key(mag, level, key, sizeof key);
    for (unsigned i = 0; i < sizeof g_mag_place / sizeof g_mag_place[0]; i++) if (!strcmp(g_mag_place[i].key, key)) return &g_mag_place[i];
    return &g_mag_place[0];   // (every look is in the table)
}
// MAG colors unlock in PSO's order, its own color first (already there): k = 1.. every MAG_COLOR_SECS equipped
// (the old 3-minute clock is gone; legacy_unlocks_freeze kept what it had given as owned)
// Bought colors (g_save.mag_col_buy) come on top: the clock unlocks the next colors in that order you don't own yet.
u32 unlock_cost(int x, int y)
{
    u32 yp = 1;
    for (int i = 0; i < CFG_UNLOCK_COST_XY_POW; i++) yp *= (u32)y;
    return (u32)(CFG_UNLOCK_COST_X * x + CFG_UNLOCK_COST_Y2 * y * y) + (u32)CFG_UNLOCK_COST_XY * (u32)x * yp;
}
static u32 mag_col_secs(int j) { return (u32)j * MAG_COLOR_SECS; }   // the j-th color by play time
static int mag_colors_earned(int mag) { return (int)(g_save.mag_time[mag] / MAG_COLOR_SECS); }   // non-default colors the clock gave
static int mag_col_bought(int mag, int k) { return (g_save.mag_col_buy[mag] >> k) & 1; }
static int mag_col_rank(int mag, int k) { int r = 0; for (int j = 1; j < k; j++) r += !mag_col_bought(mag, j); return r; }   // place in the clock's queue
int mag_color_unlocked(int mag, int k)
{
    if (k <= 0) return 1;
    if (k >= NUM_MAG_COLORS) return 0;
    return mag_col_bought(mag, k) || mag_col_rank(mag, k) < mag_colors_earned(mag);
}
u32 mag_colors_mask(int mag) { u32 m = 0; for (int k = 0; k < NUM_MAG_COLORS; k++) if (mag_color_unlocked(mag, k)) m |= 1u << k; return m; }
int mag_colors_unlocked(int mag) { int n = 0; for (int k = 0; k < NUM_MAG_COLORS; k++) n += mag_color_unlocked(mag, k); return n; }
u32 mag_color_wait(int mag, int k)
{
    if (mag_color_unlocked(mag, k)) return 0;
    u32 at = mag_col_secs(mag_col_rank(mag, k) + 1), t = g_save.mag_time[mag];
    return at > t ? at - t : 1;
}
int mag_color_next(int mag) { for (int k = 1; k < NUM_MAG_COLORS; k++) if (!mag_color_unlocked(mag, k)) return k; return -1; }
u32 mag_color_cost(int mag) { return unlock_cost(NUM_MAG_COLORS, mag_colors_unlocked(mag)); }
int mag_color_buy(int mag, int k)
{
    u32 c = mag_color_cost(mag);
    if (k <= 0 || k >= NUM_MAG_COLORS || mag_color_unlocked(mag, k) || g_save.meseta < c) return 0;
    g_save.meseta -= c; g_save.mag_col_buy[mag] |= 1u << k;
    return 1;
}
int mag_color_at(int mag, int k)
{
    int own = g_mag_default_color[mag];
    if (k <= 0) return own;
    return k - 1 < own ? k - 1 : k;   // PSO order, skipping its own
}
int mag_look_varies(const char *key)
{
    char nm[40]; snprintf(nm, sizeof nm, "magbig_%s_0", key);
    return gfx_sprite_variants(gfx_sprite_id(nm)) > 1;
}
void mag_skin_apply(int mag) { gfx_skin(mag_color(mag), 0); }

// ---- character appearances (colors 2026-12-05; PSO heads / hairstyles / faces / skin tones 2026-12-10d)
// humans / newmans: the body sprites hold costume x skin tone (PSO: skin shows on hands, ears, bare skin), v = costume * 4 + tone
static int cls_tones(int cls)
{
    char nm[16]; snprintf(nm, sizeof nm, "hf_%c_0", g_classes[cls].model);
    return !g_classes[cls].android && gfx_sprite_id(nm) >= 0 ? NUM_TONES : 1;
}
int cls_nvar(int cls)   // costumes / body colors
{
    char nm[16]; snprintf(nm, sizeof nm, "pl_%c_0", g_classes[cls].model);
    int n = gfx_sprite_variants(gfx_sprite_id(nm)), t = cls_tones(cls);
    return n / t > 0 ? n / t : 1;
}
int cls_has_hair(int cls) { return !g_classes[cls].android; }
// options of each kind, the default included (PSO class_appearance_table: humans / newmans 18 costumes, 10 hairstyles,
// 5 faces, 4 skin tones; androids 25 body colors, 5 heads)
int cos_count(int cls, int type)
{
    int an = g_classes[cls].android;
    switch (type) {
    case COS_BODY:  return cls_nvar(cls);
    case COS_HAIR:  return an ? 1 : NUM_HAIR;
    case COS_STYLE: return an ? NUM_HEADS : NUM_HAIRSTYLES;
    case COS_FACE:  return an ? 1 : NUM_FACES;
    case COS_TONE:  return an ? 1 : NUM_TONES;
    }
    return 1;
}
int cos_default(int type) { return type == COS_TONE ? 1 : 0; }   // PSO default skin = letter b
static int cos_nth(int type, int j) { return type == COS_TONE ? (j < 1 ? 0 : j + 1) : j + 1; }   // j-th non-default option
// Every kind unlocks on its own clock: the j-th non-default option of a kind after j x cos_period(kind) played with
// that character (costumes 4:30, hairstyles + hair colors 4:00, faces + skin tones 2:00; config.h)
u32 cos_period(int type)
{
    switch (type) {
    case COS_BODY: return CFG_COS_BODY_SECS;
    case COS_HAIR: case COS_STYLE: return CFG_COS_HAIR_SECS;
    default: return CFG_COS_FACE_SECS;
    }
}
static int cos_ord(int type, int idx) { return type == COS_TONE ? (idx == 0 ? 1 : idx) : idx; }   // inverse of cos_nth: 1..
int cos_queue_len(int cls) { int n = 0; for (int t = 0; t < NUM_COS; t++) n += cos_count(cls, t) - 1; return n; }   // all non-default options
// the shared queue before 2026-12-10d (costumes alternating with hair colors, CFG_COS_UNLOCK_SECS each); it kept running
// next to the per-kind clocks until 2026-12-10e (removed, user): legacy_unlocks_freeze turns what it had unlocked into owned
static int cos_old_pos(int cls, int type, int idx)
{
    int nb = cls_nvar(cls) - 1, nh = g_classes[cls].android ? 0 : NUM_HAIR - 1, b = 0, h = 0;
    if (type != COS_BODY && type != COS_HAIR) return 1 << 20;
    for (int i = 0; i < nb + nh; i++) {
        int hair = h < nh && (b >= nb || (i & 1));
        int x = hair ? ++h : ++b;
        if ((hair ? COS_HAIR : COS_BODY) == type && x == idx) return i;
    }
    return 1 << 20;
}
u32 cos_unlock_secs(int cls, int type, int idx)   // play time with the character that unlocks it (0 = default)
{
    (void)cls;
    if (idx == cos_default(type)) return 0;
    return (u32)cos_ord(type, idx) * cos_period(type);
}
// Once per save (g_save.legacy_frozen): what the old 3-minute clock had unlocked (character costumes / body colors and hair
// colors, MAG colors) but the per-kind clocks haven't yet becomes owned, as if bought, so nothing locks again. Those are
// always past the per-kind clocks' unlocks in their order, so no extra unlocks come of it.
void legacy_unlocks_freeze(void)
{
    if (g_save.legacy_frozen) return;
    for (int c = 0; c < NUM_CLASSES; c++) for (int t = COS_BODY; t <= COS_HAIR; t++)
        for (int i = 0; i < cos_count(c, t) && i < 32; i++) {
            int o = cos_old_pos(c, t, i);
            if (o < (1 << 20) && g_save.cls_time[c] >= (u32)(o + 1) * CFG_COS_UNLOCK_SECS && !cos_unlocked(c, t, i))
                g_save.cos_buy[c][t] |= 1u << i;
        }
    for (int m = 0; m < NUM_MAGS; m++) {
        int lo = (int)(g_save.mag_time[m] / CFG_COS_UNLOCK_SECS);
        for (int k = 1; k <= lo && k < NUM_MAG_COLORS; k++) if (!mag_color_unlocked(m, k)) g_save.mag_col_buy[m] |= 1u << k;
    }
    g_save.legacy_frozen = 1;
}
// Options bought with meseta (g_save.cos_buy) come on top of the clock: play time unlocks the non-default options in
// cos_unlock_secs order, skipping the bought ones - so the clock's k-th unlock (at the k-th time in that order) goes to
// the k-th option you don't own yet, and buying never wastes play time.
static int cos_bought(int cls, int type, int idx) { return idx >= 0 && idx < 32 && ((g_save.cos_buy[cls][type] >> idx) & 1); }
static int cos_order(int cls, int type, int *ord)   // non-default options, earliest by play time first
{
    int n = 0, cnt = cos_count(cls, type);
    for (int i = 0; i < cnt && n < 32; i++) if (i != cos_default(type)) {
        u32 u = cos_unlock_secs(cls, type, i); int j = n++;
        while (j > 0 && cos_unlock_secs(cls, type, ord[j - 1]) > u) { ord[j] = ord[j - 1]; j--; }
        ord[j] = i;
    }
    return n;
}
// the clock's place of option idx (-1 = bought / default): it unlocks once the play time passes the rank-th time in order
static int cos_rank(int cls, int type, const int *ord, int n, int idx)
{
    for (int j = 0, r = 0; j < n; j++) { if (cos_bought(cls, type, ord[j])) continue; if (ord[j] == idx) return r; r++; }
    return -1;
}
int cos_unlocked_at(int cls, int type, int idx, u32 secs)
{
    if (idx == cos_default(type)) return 1;
    if (idx < 0 || idx >= cos_count(cls, type)) return 0;
    if (cos_bought(cls, type, idx)) return 1;
    int ord[32], n = cos_order(cls, type, ord), r = cos_rank(cls, type, ord, n, idx);
    return r >= 0 && secs >= cos_unlock_secs(cls, type, ord[r]);
}
u32 cos_unlock_wait(int cls, int type, int idx)
{
    if (cos_unlocked(cls, type, idx)) return 0;
    int ord[32], n = cos_order(cls, type, ord), r = cos_rank(cls, type, ord, n, idx);
    if (r < 0) return 0;
    u32 at = cos_unlock_secs(cls, type, ord[r]), h = g_save.cls_time[cls];
    return at > h ? at - h : 1;
}
int cos_kind_unlocked(int cls, int type) { int n = 0; for (int i = 0; i < cos_count(cls, type); i++) n += cos_unlocked(cls, type, i); return n; }
u32 cos_buy_cost(int cls, int type) { return unlock_cost(cos_count(cls, type), cos_kind_unlocked(cls, type)); }
int cos_buy(int cls, int type, int idx)
{
    u32 c = cos_buy_cost(cls, type);
    if (idx < 0 || idx >= cos_count(cls, type) || idx >= 32 || cos_unlocked(cls, type, idx) || g_save.meseta < c) return 0;
    g_save.meseta -= c; g_save.cos_buy[cls][type] |= 1u << idx;
    return 1;
}
int cos_unlocked(int cls, int type, int idx) { return cos_unlocked_at(cls, type, idx, g_save.cls_time[cls]); }
int cos_owned(int cls)   // non-default options unlocked
{
    int n = 0;
    for (int t = 0; t < NUM_COS; t++) for (int i = 0; i < cos_count(cls, t); i++) n += i != cos_default(t) && cos_unlocked(cls, t, i);
    return n;
}
// the next option of a kind still locked (-1 = all of that kind unlocked)
int cos_next_of(int cls, int type)
{
    int best = -1; u32 bs = 0xFFFFFFFFu;
    for (int i = 0; i < cos_count(cls, type); i++) if (!cos_unlocked(cls, type, i)) { u32 u = cos_unlock_wait(cls, type, i); if (u < bs) { bs = u; best = i; } }
    return best;
}
u32 cos_next_secs(int cls)   // play time until the next new option of any kind (0 = all unlocked)
{
    u32 best = 0;
    for (int t = 0; t < NUM_COS; t++) { int i = cos_next_of(cls, t); if (i < 0) continue; u32 l = cos_unlock_wait(cls, t, i); if (!best || l < best) best = l; }
    return best;
}
int cos_unlocked_count(int cls) { return cos_owned(cls); }
const char *cos_kind(int cls, int type)
{
    int an = g_classes[cls].android;
    static const char *const k[NUM_COS] = { "Costume", "Hair color", "Hairstyle", "Face", "Skin" };
    return type == COS_BODY && an ? "Body color" : type == COS_STYLE && an ? "Head" : k[type];
}
const char *cos_name(int cls, int type, int idx, char *buf, int n)
{
    switch (type) {
    case COS_BODY: { char nm[16]; snprintf(nm, sizeof nm, "pl_%c_0", g_classes[cls].model); snprintf(buf, n, "%s", gfx_sprite_variant_label(gfx_sprite_id(nm), idx * cls_tones(cls))); break; }
    case COS_HAIR: snprintf(buf, n, "%s", g_hair[idx % NUM_HAIR].name); break;
    case COS_STYLE: snprintf(buf, n, "%s %d", g_classes[cls].android ? "Head" : "Hairstyle", idx + 1); break;
    case COS_FACE: snprintf(buf, n, "Face %d", idx + 1); break;
    default: snprintf(buf, n, "Skin %d", idx + 1); break;
    }
    return buf;
}
// the saved choice (anything not unlocked falls back to the PSO default)
void appear_saved(int cls, Appear *a)
{
    int v[NUM_COS] = { g_save.cls_skin[cls], g_save.cls_hair[cls] % NUM_HAIR, g_save.cls_style[cls], g_save.cls_face[cls],
                       g_save.cls_tone[cls] ? g_save.cls_tone[cls] - 1 : cos_default(COS_TONE) };
    for (int t = 0; t < NUM_COS; t++) { if (!cos_unlocked(cls, t, v[t])) v[t] = cos_default(t); a->v[t] = v[t]; }
}
void appear_store(int cls, const Appear *a)
{
    g_save.cls_skin[cls] = (u8)a->v[COS_BODY]; g_save.cls_hair[cls] = (u8)a->v[COS_HAIR]; g_save.cls_style[cls] = (u8)a->v[COS_STYLE];
    g_save.cls_face[cls] = (u8)a->v[COS_FACE]; g_save.cls_tone[cls] = (u8)(a->v[COS_TONE] + 1);
}
// A character sprite = headless body + appearance layers (tools/sprites.js): humans / newmans hf_ (head: face x skin
// variants) then hh_<style> (hair + hat: costume variants + hair color); androids hd_<head> (body color variants).
// body_id = a pl_<L>_<d>[_<f>] or plbig_<L>_<d>[_<f>] sprite. scale 1 + no solid = gfx_sprite_ex (mode = flash etc.).
static void spr_draw(int id, int x, int y, int scale, int flip, int mode, u32 solid)
{
    if (id < 0) return;
    if (scale == 1 && !solid) gfx_sprite_ex(id, x, y, mode, flip); else gfx_sprite_scaled(id, x, y, scale, flip, solid);
}
void player_layer_ids(int cls, const Appear *a, int body_id, int out[2])
{
    const char *nm = gfx_sprite_name(body_id), *u = strchr(nm, 0x5F);
    out[0] = out[1] = -1;
    if (!u || !u[1]) return;
    int big = !strncmp(nm, "plbig_", 6);
    const char *tail = u + 2, *sz = big ? "big" : "";   // tail = "_<d>[_<f>]"
    char b[40]; int L = u[1];
    if (g_classes[cls].android) { snprintf(b, sizeof b, "hd%s_%c_%02d%s", sz, L, a->v[COS_STYLE], tail); out[0] = gfx_sprite_id(b); return; }
    snprintf(b, sizeof b, "hf%s_%c%s", sz, L, tail); out[0] = gfx_sprite_id(b);
    snprintf(b, sizeof b, "hh%s_%c_%02d%s", sz, L, a->v[COS_STYLE], tail); out[1] = gfx_sprite_id(b);
}
void player_draw_ids(int cls, const Appear *a, int body_id, const int lay[2], int x, int y, int scale, int flip, int mode, u32 solid)
{
    u32 hair = g_hair[a->v[COS_HAIR] % NUM_HAIR].rgb;
    gfx_skin(cls_tones(cls) > 1 ? a->v[COS_BODY] * NUM_TONES + a->v[COS_TONE] : a->v[COS_BODY], 0);
    spr_draw(body_id, x, y, scale, flip, mode, solid);
    if (g_classes[cls].android) gfx_skin(a->v[COS_BODY], 0);
    else gfx_skin(a->v[COS_FACE] * NUM_TONES + a->v[COS_TONE], 0);
    spr_draw(lay[0], x, y, scale, flip, mode, solid);
    gfx_skin(a->v[COS_BODY], hair);
    spr_draw(lay[1], x, y, scale, flip, mode, solid);
    gfx_skin_reset();
}
void player_draw(int cls, const Appear *a, int body_id, int x, int y, int scale, int flip, int mode, u32 solid)
{
    Appear sv; if (!a) { appear_saved(cls, &sv); a = &sv; }
    int lay[2]; player_layer_ids(cls, a, body_id, lay);
    player_draw_ids(cls, a, body_id, lay, x, y, scale, flip, mode, solid);
}
