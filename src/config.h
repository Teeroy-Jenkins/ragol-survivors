// Ragol Survivors - settings you can change.
//
// Change a value, save, then double-click build.bat. Keep the f at the end of a decimal number (0.7f).
// Weapons, techniques, units, classes, enemies (HP, damage, speed) and waves are tables in src/data.c, one row per thing.
//
//    1  DIFFICULTY              the four difficulties, growth over a run, stage factors
//    2  BOSS ATTACK DAMAGE      one line per attack of every boss
//    3  BOSS BEHAVIOUR          how often, how fast and how big their attacks are
//    4  ENEMY BEHAVIOUR         special attacks of ordinary enemies
//    5  RUN AND ENDLESS         run length, elites, Endless, ENDLESS+
//    6  PLAYER                  speed, invulnerability, reviving, EXP
//    7  WEAPONS AND TECHNIQUES  item damage, freezing, confusion, Foie, Resta
//    8  KNOCKBACK               base push and one line per item
//    9  ARMOR AND UNITS         armor, Flame Barrier, Heavenly units
//   10  PHOTON BLASTS           charge and damage of each one
//   11  MAGS                    EXP, evolutions, what they unlock
//   12  MATERIALS               effects and prices
//   13  DROPS AND REWARDS       meseta, monomates, telepipes, crates, red boxes
//   14  APPEARANCES             unlock times and prices
//   15  LOOK                    windows, HUD, numbers, small visuals
//   16  SOUND
//   17  VIDEO                   Xbox and PC output, GPU limits
//
// Lengths are in seconds, distances in pixels, speeds in pixels a second, unless a line says otherwise.
#ifndef CONFIG_H
#define CONFIG_H


// =====================================================================================================================
//  1  DIFFICULTY
// =====================================================================================================================
//                                      Normal     Hard       Very Hard  Ultimate
#define CFG_DIFF_BOSS_HP              { 1.3f,      2.8f,      5.7f,      11.4f }  // boss HP
#define CFG_DIFF_BOSS_DMG             { 1.4f,      1.6f,      1.8f,      2.4f }   // boss damage: every attack in group 2
#define CFG_DIFF_HP                   { 1.3f,      2.4f,      4.0f,      6.5f }   // enemy HP
#define CFG_DIFF_DMG                  { 1.1f,      1.6f,      2.2f,      2.8f }   // enemy damage
#define CFG_DIFF_REWARD               { 1.0f,      1.5f,      2.2f,      2.5f }   // EXP and meseta

// Growth over a run: enemy HP x (1 + minutes x A + minutes^2 x B), damage x (1 + minutes x C). Boss HP does not grow
#define CFG_ENEMY_HP_PER_MIN          0.34f       // A
#define CFG_ENEMY_HP_PER_MIN2         0.074f      // B
#define CFG_ENEMY_DMG_PER_MIN         0.05f       // C (bosses too)

// Stage factors on top (the Forest is x1)
#define CFG_CAVE_HP                   1.50f       // enemy HP
#define CFG_MINE_HP                   1.15f
#define CFG_RUINS_HP                  1.20f
#define CFG_CAVE_DMG                  1.30f       // enemy damage
#define CFG_MINE_DMG                  1.00f
#define CFG_RUINS_DMG                 1.05f
#define CFG_BOSS_DMG_CAVE             1.15f       // boss damage: De Rol Le
#define CFG_BOSS_DMG_MINE             1.15f       //   Vol Opt
#define CFG_BOSS_DMG_RUINS            1.25f       //   Dark Falz


// =====================================================================================================================
//  2  BOSS ATTACK DAMAGE
// =====================================================================================================================
// One line per attack, x the boss's own damage: 1.0 = full, 0.5 = half, 2.0 = double.
// HP you lose = boss damage in data.c (Dragon 30, De Rol Le 28, Vol Opt 28, Dark Falz 30) x the line below
//               x CFG_DIFF_BOSS_DMG x the stage factor x growth over the run, less your armor (at least 1).
// One hit never takes more than CFG_HIT_MAX (group 6) of your max HP, whatever these numbers say.

// To change a whole boss at once, change its damage in data.c (Dark Falz: the "falz1" row counts for all his forms).

// Dragon / Sil Dragon (also when it comes back in Endless)
#define CFG_ATK_DRAGON_BREATH         0.60f       // breath fan, each fireball (Ultimate: each ice shard)
#define CFG_ATK_DRAGON_DIVE           3.50f       // dive down the red lane
#define CFG_ATK_DRAGON_TOUCH          1.00f       // touching it outside a dive

// De Rol Le / Dal Ra Lie
#define CFG_ATK_DRL_BEAM              0.90f       // beam across the raft
#define CFG_ATK_DRL_BULLET            0.55f       // photon bullet fan, each bullet
#define CFG_ATK_DRL_MINE              0.50f       // touching a floating mine
#define CFG_ATK_DRL_DEBRIS            0.90f       // rocks from the ceiling
#define CFG_ATK_DRL_MINE_BURST        0.60f       // Ultimate: a mine that runs out bursts, each bullet
#define CFG_ATK_DRL_LEAP              0.95f       // Ultimate: his leap over the raft

// Vol Opt / Vol Opt ver.2, phase 1 (screens and pillars)
#define CFG_ATK_VO1_PILLAR            1.30f       // shock from a red pillar you did not break in time
#define CFG_ATK_VO1_DEBRIS            0.90f       // chunks from the ceiling
#define CFG_ATK_VO1_MISSILE           0.45f       // homing missiles from the lit screen, each
#define CFG_ATK_VO1_PRISON            0.30f       // Ultimate: electric prison, each shock (one every 0.5 s)
// phase 2 (Vol Opt himself)
#define CFG_ATK_VO2_LASER             0.75f       // sweeping floor lasers
#define CFG_ATK_VO2_MISSILE           0.45f       // homing missiles, each
#define CFG_ATK_VO2_DEBRIS            1.00f       // chunks from the ceiling (from the 2nd overheat on)

// Dark Falz (the Darvants' touch is ordinary enemy damage: their row in data.c)
#define CFG_ATK_FZ2_BLAST             0.80f       // phase 2, Darvants: blast rings from the obelisk
#define CFG_ATK_FZ3_BLAST             1.00f       // phase 3, first form: blast rings
#define CFG_ATK_FZ3_ICE               0.50f       //   freezing lane
#define CFG_ATK_FZ3_ORB               0.65f       //   orb volley, each orb
#define CFG_ATK_FZ4_BLAST             1.35f       // phase 4, second form: blast rings
#define CFG_ATK_FZ4_ICE               0.60f       //   freezing lanes
#define CFG_ATK_FZ4_ORB               0.80f       //   orb volley, each orb
#define CFG_ATK_FZ5_GRANTS            1.50f       // phase 5, Ultimate: Grants pillar
#define CFG_ATK_FZ5_MEGID             1.215f      //   Megid, each dark bolt
#define CFG_ATK_FZ5_SLASH             1.80f       //   arm slash


// =====================================================================================================================
//  3  BOSS BEHAVIOUR
// =====================================================================================================================
// Boss HP is in data.c (x CFG_DIFF_BOSS_HP). Damage of each attack: group 2.
#define CFG_BOSS_LAND_DELAY           1.8f        // from entering the arena to the boss landing
#define CFG_BOSS_ENRAGE_HP            0.5f        // below this share of its HP a boss gets faster and meaner

// Dragon
#define CFG_DRAGON_BREATH_CD          2.1f        // time between breath fans (enraged: x0.8, and 13 fireballs instead of 9)
#define CFG_DRAGON_BREATH_SPD         230.0f      // fireball speed
#define CFG_DRAGON_DIVE_EVERY         2           // a dive after every Nth fan (enraged: after every fan)
#define CFG_DRAGON_WINDUP             0.7f        // wind-up before the dive (the lane locks at 0.45)
#define CFG_ULT_FROST_SECS            2.0f        // Ultimate: frost patches of an ice fan stay this long ...
#define CFG_ULT_FROST_R               40.0f       //   ... with this radius (they chill you, no damage)

// De Rol Le
#define CFG_DRL_ATK_CD                0.8f        // time between attacks
#define CFG_DRL_ATK_CD2               0.6f        //   ... enraged
#define CFG_DRL_SHOT_SPD              270.0f      // photon bullet speed
#define CFG_DRL_IDLE_MIN              2.0f        // he rests beside the raft (your turn) for MIN ...
#define CFG_DRL_IDLE_MAX              3.5f        //   ... to MAX seconds
#define CFG_DRL_MINE_DRIFT            40.0f       // Ultimate: his mines drift toward you at this speed ...
#define CFG_DRL_MINE_BURST_N          6           //   ... and burst into this many bullets
#define CFG_DRL_LEAP_TELL             1.0f        // Ultimate: warning before his leap comes down

// Vol Opt, phase 1
#define CFG_VO_PILLARS_PER_ROUND      3           // red pillars in a row, then the face round
#define CFG_VO_PILLAR_CHARGE          4.5f        // time to break a red pillar before it shocks you
#define CFG_VO_FACE_SECS              4.5f        // the face stays on one screen this long
#define CFG_VO_FACE_MIS_CD            3.2f        // face round: the lit screen fires 2 missiles this often
#define CFG_VO_DEBRIS_CD              0.95f       // face round: time between ceiling chunks
#define CFG_VO_PRISON_TELL            1.0f        // Ultimate: the prison's square glows this long before it closes ...
#define CFG_VO_PRISON_SECS            2.0f        //   ... then holds you this long
#define CFG_VO_PRISON_HALF            70.0f       //   half its width
// phase 2
#define CFG_VO_ESCALATE_SECS          8.0f        // he overheats this often: +1 missile, faster sweep, +1 laser every 2nd time
#define CFG_VO_SWEEP                  0.55f       // laser sweep, radians a second
#define CFG_VO_P2_MIS_CD              3.0f        // time between missile volleys (-0.3 per overheat, 1.2 at least)
#define CFG_VO_P2_MIS_N               3           // missiles in the first volleys (+1 per overheat, 8 at most)
// both phases (missile speed: CFG_MISSILE_SPD in group 4)
#define CFG_VO_MIS_TURN               1.7f        // how fast his missiles turn, radians a second
#define CFG_VO_MIS_LIFE               5.0f        // how long a missile flies

// Dark Falz, start and phase 2 (Darvants)
#define CFG_FZ_OBELISK_R              130.0f      // walk this close to the obelisk to start the fight
#define CFG_FZ_DARV_GOAL              100000.0f   // damage to Darvants that ends phase 2 (x CFG_DIFF_BOSS_HP)
#define CFG_FZ_DARV_RING_CD           1.7f        // a ring of Darvants this often ...
#define CFG_FZ_DARV_RING_N            14          //   ... this many in a ring ...
#define CFG_FZ_DARV_CAP               100         //   ... and at most this many alive
#define CFG_FZ_P2_BLAST_CD            4.0f        // the obelisk's blasts land this often
// phase 3 (first form)
#define CFG_FZ_BLAST_CD               3.0f        // time between blast rings
#define CFG_FZ_ICE_CD                 4.6f        //   freezing lanes
#define CFG_FZ_ORB_CD                 3.5f        //   orb volleys
#define CFG_FZ_DARV_CD                7.0f        //   calls of 8 Darvants
#define CFG_FZ_ORB_SPD                240.0f      // orb speed
// phase 4 (second form, circles the rim)
#define CFG_FZ_BLAST_CD4              2.2f        // time between blast rings
#define CFG_FZ_ICE_CD4                3.0f        //   freezing lanes
#define CFG_FZ_ORB_CD4                2.0f        //   orb volleys
#define CFG_FZ_ORB_SPD4               270.0f      // orb speed
#define CFG_FZ_ORBIT_SPEED4           0.6f        // circling speed, radians a second
#define CFG_FZ_TURN_MIN               3.5f        // he stops every MIN ...
#define CFG_FZ_TURN_MAX               6.5f        //   ... to MAX seconds ...
#define CFG_FZ_STOP_SECS              0.9f        //   ... hangs there this long, then flies the other way
// Ultimate, phases 2 to 4
#define CFG_ULT_FZ_BLAST_R            1.25f       // blast rings are this much wider
#define CFG_ULT_FZ_ORB_LIFE           2.0f        // orbs fly this much longer
// phase 5 (Ultimate, third form)
#define CFG_FZ5_HP                    280000.0f   // his HP (x CFG_DIFF_BOSS_HP)
#define CFG_FZ5_INTRO                 2.2f        // the glyph circle opens and he comes down (no attacks, can't be hit)
#define CFG_FZ5_TELL                  0.8f        // he points at you this long before an attack lands
#define CFG_FZ5_GRANTS_CD             3.0f        // time to the next attack after Grants or a slash
#define CFG_FZ5_MEGID_CD              3.0f        //   ... after Megid
#define CFG_FZ5_SLASH_EVERY           3           // every Nth attack is an arm slash ...
#define CFG_FZ5_UP_SECS               1.5f        //   ... and then he rises out of reach this long
#define CFG_FZ5_GRANTS_R              70.0f       // Grants pillar radius
#define CFG_FZ5_MEGID_N               5           // Megid bolts per cast
#define CFG_FZ5_MEGID_SPD             260.0f      //   their speed
#define CFG_FZ5_SLASH_W               46.0f       // half the width of the slash's lane
#define CFG_FZ5_PORTAL_DY             304         // the exit portal opens this far south of the middle


// =====================================================================================================================
//  4  ENEMY BEHAVIOUR
// =====================================================================================================================
// Used by several enemies
#define CFG_CHILL_SECS                2.5f        // ice (Chaos Sorcerer, Sil Dragon, Dark Falz) slows you this long ...
#define CFG_CHILL_MOVE                0.55f       //   ... to this share of your speed
#define CFG_LASER_BOLT_SPD            290.0f      // Gillchic and Dark Gunner laser bolts: speed
#define CFG_LASER_BOLT_R              2.0f        //   hit radius (you add 10)
#define CFG_LASER_BOLT_LEN            18.0f       //   length as drawn
#define CFG_MISSILE_SPD               160.0f      // homing missiles (Garanz, Vol Opt, Endless): speed (you run 120)
#define CFG_MISSILE_TURN              0.4f        //   how fast they turn, radians a second (Vol Opt's: CFG_VO_MIS_TURN)

// Mine
#define CFG_DUBSWITCH_R               520.0f      // Dubswitch: restarts Dubchics that fall this close to it ...
#define CFG_DUBSWITCH_REVIVE          3.0f        //   ... after this long
#define CFG_DUBSWITCH_BOOT            4.0f        //   boots 2 fresh ones this often if fewer than 4 stand by it
#define CFG_DUBSWITCH_ARROWS          3           //   arrows at the screen's edge for the nearest this many
#define CFG_GILLCHIC_CD               4.5f        // Gillchic: time between lasers
#define CFG_GARANZ_CD                 5.0f        // Garanz: time between volleys of 4 homing missiles
#define CFG_MISSILE_DMG               0.4f        //   each missile, x its damage
#define CFG_SINOW_BLINK_CD            6.2f        // Sinow Beat: time between blinks next to you
#define CFG_CANANE_ESCORTS            5           // Canane: Canadines circling it ...
#define CFG_CANANE_RING               56.0f       //   ... at this distance
#define CFG_CAN_HUNT_R                360.0f      // Canane and Canadine chase you from this distance

// Ruins
#define CFG_DELSABER_CD               4.5f        // Delsaber: time between leaps
#define CFG_BELRA_CD                  4.5f        // Dark Belra: time between rocket fists
#define CFG_SORC_CD                   3.2f        // Chaos Sorcerer: time between spells ...
#define CFG_SORC_BLINK_CD             5.0f        //   ... and between teleports away from you
#define CFG_BRINGER_CD                6.0f        // Chaos Bringer: time between charges


// =====================================================================================================================
//  5  RUN AND ENDLESS
// =====================================================================================================================
// The boss portal opens after
#define CFG_RUN_TIME                  900.0f      // 15:00
#define CFG_RUN_TIME_ULT              1080.0f     // Ultimate: 18:00 (the wave tables in data.c carry it too)
#define CFG_RUN_TIME_ULT_RUINS        1200.0f     // Ultimate Ruins: 20:00

// Elites: tougher, outlined in gold, always with a red box
#define CFG_ELITE_SECS                35          // one this often in Endless ...
#define CFG_ULT_ELITE_START           720         //   ... and on Ultimate from this time of the run on (12:00)
#define CFG_ELITE_HP                  8.0f        // x HP
#define CFG_ELITE_DMG                 1.3f        // x damage
#define CFG_ELITE_REWARD              5.0f        // x EXP and meseta

// Endless (after the boss), on top of the growth in group 1
#define CFG_ENDLESS_HP_PER_MIN        0.80f       // enemy HP, + this share per minute
#define CFG_ENDLESS_DMG_PER_MIN       0.07f       // damage, + this share per minute
#define CFG_ENDLESS_EVENT_SECS        45          // a horde this often
#define CFG_ENDLESS_DRAGON_SECS       300         // the stage's big threat this often (Dragon, Pan Arms, Garanz, Chaos Bringer)
#define CFG_ENDLESS_HAZARD_FIRST      75          // the first stage hazard after this long (fire rain, cave-in, lasers, darkness) ...
#define CFG_ENDLESS_HAZARD_SECS       50          //   ... then one this often
#define CFG_ENDLESS_HAZARD_DMG        1.0f        //   its damage, x a Hildebear's at that time
#define CFG_ENDLESS_MILESTONE_SECS    300         // a meseta bonus this often ...
#define CFG_ENDLESS_MILESTONE_MESETA  60          //   ... this x its number x the difficulty's reward

// ENDLESS+: a second ramp that multiplies up every minute
#define CFG_ENDLESS2_START            1260        // from this time of the run on (21:00), or when Endless starts if that is later
#define CFG_ULT_ENDLESS2_AFTER        180         // Ultimate: this long after the portal time instead (21:00, Ruins 23:00)
#define CFG_ENDLESS2_HP_GROWTH        1.35f       // enemy HP, x this per minute
#define CFG_ENDLESS2_DMG_GROWTH       1.06f       // damage, x this per minute
#define CFG_ENDLESS2_RATE_PER_MIN     0.15f       // enemies per second, + this share per minute ...
#define CFG_ENDLESS2_RATE_MAX         26.0f       //   ... up to this many
#define CFG_ENDLESS2_CAP_PER_MIN      20          // enemies alive at once, + this many per minute
#define CFG_ENDLESS2_EVENT_SECS       30          // hordes this often; hazards and elites come faster by the same share
#define CFG_ENDLESS2_BOSS_SECS        180         // the big threat this often


// =====================================================================================================================
//  6  PLAYER
// =====================================================================================================================
#define CFG_PLAYER_SPEED              120.0f      // at Speed 100 (classes and units change it)
#define CFG_HIT_MAX                   0.90f       // one hit takes at most this share of your max HP, from anything (1.0 or more = no limit)
#define CFG_HIT_INVULN                0.5f        // you can't be hit again for this long after a hit ...
#define CFG_DODGE_INVULN              0.2f        //   ... after a dodge ("MISS")
#define CFG_SCAPE_INVULN              2.5f        //   ... after a Scape Doll revived you ...
#define CFG_SCAPE_REVIVE_HP           0.5f        //   ... with this share of your max HP
// EXP to the next level: Lv1-19 A + (level - 1) x B, Lv20-39 C + (level - 20) x D, from Lv40 E + (level - 40) x F
#define CFG_EXP_CURVE                 { 5, 10, 195, 13, 455, 16 }  // A, B, C, D, E, F


// =====================================================================================================================
//  7  WEAPONS AND TECHNIQUES
// =====================================================================================================================
#define CFG_ITEM_DMG                  0.32f       // all weapons, techniques, traps and combos, x damage
#define CFG_ITEM_LV_GROWTH            0.28f       // + this share of damage per item level
#define CFG_TECH_DMG                  0.85f       // techniques, x damage on top

// Single items
#define CFG_FOIE_LV_GROWTH            0.03f       // Foie: + this share of damage per level instead (each level adds a fireball)
#define CFG_FOIE_GAP                  0.075f      //   time between the fireballs of a volley
#define CFG_FOIE_PAUSE                3.0f        //   Lv.30: pause between its two volleys, in fireballs
#define CFG_RESTA_HEAL                0.70f       // Resta and Snow Queen: x healing ...
#define CFG_RESTA_SHIELD              0.50f       //   ... and x the shield their overheal turns into
#define CFG_RESTA_CLASS               0.20f       //   FOmarl heals + this share more
#define CFG_SHIELD_CAP_LV1            0.10f       // Shield from Resta, Snow Queen and Sacred Cloth: holds this share of max HP at Lv1 ...
#define CFG_SHIELD_CAP_MAX            0.50f       //   ... and this with Resta Lv.30, Snow Queen or Morning Prayer
#define CFG_SHIELD_BREAK_SECS         3.0f        //   once it breaks you can't gain any for this long
#define CFG_MEGID_CURSE               0.10f       // Megid's curse: this share of the enemy's max HP on top of the hit
#define CFG_ZONDE_RUNNER              300.0f      // Zonde and Storm Wand: Indra hit a red box runner this close first

// Freezing and confusion
#define CFG_FREEZE_DUR                0.6f        // every freeze lasts x this
#define CFG_FREEZE_DR                 0.09f       // each further freeze on the same enemy is shorter by this share ...
#define CFG_FREEZE_DR_MAX             0.90f       //   ... down to this much shorter
#define CFG_CONFUSE_DR                0.09f       // the same for confusion ...
#define CFG_CONFUSE_DR_MAX            0.90f
#define CFG_CONFUSED_DMG              0.10f       // confused enemies take + this share of damage
#define CFG_FREEZE_PASS_R             40.0f       // Gibarta Lv.30 and Ice Staff: Dagon: a frozen enemy's death freezes others this close

// FOnewm: every element cast adds a stack
#define CFG_FLOW_AREA                 0.04f       // + this share of technique area per stack (5 at most)
#define CFG_FLOW_T                    1.0f        // a stack lasts this long

// Area (how big attacks are; each item's own size is in data.c)
#define CFG_HUNTER_AREA               0.20f       // Hunters: + this share of melee area
#define CFG_SPIRAL_REACH              0.80f       // Gifoie and Magical Piece: spirals go this share of the way to the top of the screen at most


// =====================================================================================================================
//  8  KNOCKBACK
// =====================================================================================================================
// Push of a hit = NUDGE (or HEAVY for knockback attacks) x the item's value below x Psy Armor, less for big enemies.
// Bosses are never pushed. 220 moves a small enemy about 25 px, 140 about 16 px.
#define CFG_KNOCK_NUDGE               45.0f       // every hit
#define CFG_KNOCK_HEAVY               220.0f      // knockback attacks (melee arcs, Katana's wave, blasts, Damage Trap ...)
#define CFG_KNOCK_IMMUNE              0.5f        // after a push, only a stronger one moves the enemy again for this long
#define CFG_FROZEN_KNOCK              0.03f       // frozen enemies take this share of it
#define CFG_PSY_KNOCK_LV              0.125f      // Psy Armor: + this share per level
#define CFG_PSY_KNOCK_EVO             1.0f        // Spirit Garment: Psy Armor's bonus x this

// Per item (1.0 = as above). Evolutions use their item's value, a combo uses its own for every shot it fires
#define CFG_KNOCK_TABLE(K) \
    /* melee */ \
    K(I_SABER,       1.0f)  /* Saber > DB's Saber > Excalibur                */ \
    K(I_SWORD,       1.0f)  /* Sword > Flowen's Sword                        */ \
    K(I_DAGGER,      1.0f)  /* Dagger > Ripper                               */ \
    K(I_PARTISAN,    1.0f)  /* Partisan > Gae Bolg                           */ \
    K(I_SLICER,      1.0f)  /* Slicer > Slicer of Assassin                   */ \
    K(I_KATANA,      1.0f)  /* Katana > Agito > Orotiagito                   */ \
    K(I_TWINSWORD,   1.0f)  /* Twin Swords > Asuka                           */ \
    /* guns */ \
    K(I_HANDGUN,     1.0f)  /* Handgun > Varista                             */ \
    K(I_RIFLE,       1.0f)  /* Rifle > Frozen Shooter                        */ \
    K(I_MECHGUN,     1.0f)  /* Mechgun > Yasminkov 9000M                     */ \
    K(I_SHOT,        1.0f)  /* Shot > Spread Needle                          */ \
    K(I_BAZOOKA,     1.0f)  /* Bazooka > Ano Bazooka > Cannon Rouge          */ \
    K(I_LAUNCHER,    1.0f)  /* Launcher > Phonon Maser > Guilty Light        */ \
    /* techniques */ \
    K(I_FOIE,        1.0f)  /* Foie                                          */ \
    K(I_GIFOIE,      0.4f)  /* Gifoie                                        */ \
    K(I_RAFOIE,      0.8f)  /* Rafoie                                        */ \
    K(I_BARTA,       1.0f)  /* Barta                                         */ \
    K(I_GIBARTA,     0.6f)  /* Gibarta                                       */ \
    K(I_RABARTA,     0.4f)  /* Rabarta                                       */ \
    K(I_ZONDE,       0.8f)  /* Zonde                                         */ \
    K(I_GIZONDE,     0.8f)  /* Gizonde                                       */ \
    K(I_GRANTS,      0.6f)  /* Grants > Mercurius Rod                        */ \
    K(I_MEGID,       1.0f)  /* Megid                                         */ \
    K(I_RESTA,       1.0f)  /* Resta                                         */ \
    /* traps */ \
    K(I_DTRAP,       1.0f)  /* Damage Trap                                   */ \
    K(I_FTRAP,       1.0f)  /* Freeze Trap                                   */ \
    K(I_CTRAP,       1.0f)  /* Confuse Trap                                  */ \
    /* barrier */ \
    K(I_FLAMEB,      1.0f)  /* Flame Barrier > Red Ring (ring, x CFG_KNOCK_FLAMEB; Luminous Field too) */ \
    /* combos */ \
    K(I_LAVIS,       1.0f)  /* Lavis Cannon                                  */ \
    K(I_BLADEDANCE,  1.0f)  /* Blade Dance                                   */ \
    K(I_VJAYA,       1.0f)  /* Vjaya                                         */ \
    K(I_JUSTICE,     1.0f)  /* H&S25 Justice                                 */ \
    K(I_BARANZ,      0.4f)  /* Baranz Launcher                               */ \
    K(I_AGNI,        0.6f)  /* Psycho Wand > Fire Scepter: Agni              */ \
    K(I_DAGON,       0.4f)  /* Ice Staff: Dagon                              */ \
    K(I_INDRA,       0.6f)  /* Storm Wand: Indra                             */ \
    K(I_SOULBANISH,  1.0f)  /* Soul Banish                                   */ \
    K(I_FROSTCHAOS,  0.8f)  /* Frost Chaos Mine                              */ \
    K(I_SANGE,       1.0f)  /* Sange & Yasha                                 */ \
    K(I_FIMPACT,     1.0f)  /* Final Impact                                  */ \
    K(I_MOTAV,       0.6f)  /* Magical Piece                                 */ \
    K(I_SNOWQUEEN,   0.4f)  /* Snow Queen                                    */ \
    K(I_METEORMINE,  0.6f)  /* Meteor Smash                                  */


// =====================================================================================================================
//  9  ARMOR AND UNITS
// =====================================================================================================================
#define CFG_ARMOR_DFP_LV              0.5f        // armor points per armor level
#define CFG_BARRIER_DFP_LV            0.25f       //   per barrier level
#define CFG_LEGS_SPEED                0.04f       // Legs: + this share of move speed per level
#define CFG_TP_AREA                   0.0375f     // TP: + this share of technique area per level (its text is in data.c)
#define CFG_GRAND_AREA                0.0225f     // Grand Armor: + this share of melee area per level, Black Hound Cuirass x1.25 (texts in data.c)
#define CFG_SECID_UNIT_W              5           // your Section ID's units are offered more often (added to 16 for new, 22 for owned)

// Sacred Cloth
#define CFG_SACRED_SHIELD             0.01f       // a kill gives this share of max HP as shield ...
#define CFG_SACRED_SHIELD_EVO         0.02f       //   ... Morning Prayer and Holiness Armor: this
#define CFG_SACRED_CD                 0.5f        //   ... at most once in this time

// Flame Barrier
#define CFG_FLAMEB_TRIGGER            45.0f       // bursts when an enemy comes this close
#define CFG_FLAMEB_CD                 4.0f        // recharge at Lv1 ...
#define CFG_FLAMEB_CD_MAXLV           0.8f        //   ... and at Lv8 (Red Ring and Luminous Field too)
#define CFG_KNOCK_FLAMEB              700.0f      // push of the burst (about 80 px)
#define CFG_KNOCK_FLAMEB_EVO          1.4f        //   Red Ring: x this

// Heavenly units
#define CFG_FORK_DMG                  0.10f       // Arms: each fork deals this share of the shot's damage ...
#define CFG_FORK_ANGLE                0.52f       //   ... and flies off at this angle, radians
#define CFG_ADREN_SPEED               0.05f       // Legs: + this share of speed after you are hit ...
#define CFG_ADREN_T                   2.0f        //   ... for this long
#define CFG_SECOND_WIND_HP            0.25f       // HP: once a run a killing hit leaves you this share of max HP
#define CFG_ABILITY_LV                0.001f      // Ability: + this share of all combat stats per player level
#define CFG_LUCK_STACK                0.02f       // Luck: + this crit chance per stack (10 at most) ...
#define CFG_LUCK_STACK_T              1.0f        //   ... each lasts this long
#define CFG_BATTLE_KILL_CD            0.02f       // Battle: a melee kill takes this share off the weapon's cooldown
#define CFG_TECH_SHARD_DMG            15.0f       // Technique: base damage of a shard ...
#define CFG_TECH_SHARD_SPEED          380.0f      //   ... and its speed
#define CFG_TP_BLAST                  0.10f       // TP: a technique crit explodes for this share of its damage ...
#define CFG_TP_BLAST_R                40.0f       //   ... with this radius
#define CFG_MIND_BURST                0.30f       // Mind: a technique kill bursts for this share of the killing hit ...
#define CFG_MIND_BURST_R              50.0f       //   ... with this radius


// =====================================================================================================================
// 10  PHOTON BLASTS
// =====================================================================================================================
// Charge
#define CFG_PB_FILL_SECS              30.0f       // time to fill the gauge at charge speed 1 and player Lv1
#define CFG_PB_LEVEL_RATE             0.02f       // + this share of charge per player level
#define CFG_PB_CHARGE_FAST            1.2f        // charge speed: Farlla, Estlla
#define CFG_PB_CHARGE_SLOW            0.6f        //   Golla, Pilla, Mylla & Youlla
#define CFG_PB_CHARGE_SLOWEST         0.27f       //   Leilla
#define CFG_PB_CHARGE_BAR_FULL        1.33f       // the menu's charge bar is full at this speed

// Damage = the blast's value below x your best weapon or technique multiplier x these
#define CFG_PB_DMG_BASE               1.5f        // all damaging blasts
#define CFG_PB_DMG_MAG_LV             0.005f      // + this share per MAG level
#define CFG_PB_DMG_PLAYER_LV          0.02f       // + this share per player level
#define CFG_PB_BOSS                   4.0f        // Farlla, Golla's shockwave and Pilla: x this on bosses

// Farlla: rings of fire
#define CFG_PB_FARLLA_DMG             36.0f       // per ring (3 rings)
#define CFG_PB_FARLLA_R               250.0f      // reach
#define CFG_PB_FARLLA_EVERY           0.35f       // time between rings
// Estlla: homing missiles
#define CFG_PB_ESTLLA_DMG             40.0f       // per missile
#define CFG_PB_ESTLLA_N               24          // missiles (fired in pairs)
#define CFG_PB_ESTLLA_R               24.0f       // burst radius
#define CFG_PB_ESTLLA_SPEED           560.0f      // top speed
#define CFG_PB_ESTLLA_STAGGER         0.045f      // time between pairs
#define CFG_PB_ESTLLA_ARM             0.3f        // a missile can't burst before this
// Golla: shockwave, then lightning
#define CFG_PB_GOLLA_DMG              165.0f      // shockwave, every enemy on screen
#define CFG_PB_GOLLA_BOLTS            12          // lightning bolts on the toughest enemies
#define CFG_PB_GOLLA_BOLT_DMG         36.0f       // per bolt
#define CFG_PB_GOLLA_BOLT_R           40.0f       // bolt radius
// Pilla: blast, then pillars of light
#define CFG_PB_PILLA_DMG              270.0f      // blast around you
#define CFG_PB_PILLA_R                115.0f      // its radius
#define CFG_PB_PILLA_STEPS            6           // pillars on each of the three arms
#define CFG_PB_PILLAR_DMG             75.0f       // per pillar
#define CFG_PB_PILLAR_R               44.0f       // pillar radius
// Mylla & Youlla: you get stronger
#define CFG_PB_MYLLA_SECS             4.0f        // for this long
#define CFG_PB_MYLLA_DMG              2.5f        // x damage
#define CFG_PB_MYLLA_DEF              1.5f        // damage taken / this
// Floor glyph
#define CFG_PB_GLYPH_SECS             1.4f        // stays this long
#define CFG_PB_GLYPH_R                78          // radius


// =====================================================================================================================
// 11  MAGS
// =====================================================================================================================
#define CFG_MAG_EXP_GAIN              2.5f        // a MAG earns this x the EXP you pick up
#define CFG_MAG_EXP_STEP              150         // EXP to the next level = this x its level
#define CFG_MAG_PT                    0.0012f     // each stat point = +0.12%
#define CFG_MAG_EVO_LV                { 1, 10, 50, 100 }           // levels of its evolutions
#define CFG_MAG_PB_LV                 { 10, 35, 50, 60, 75, 100 }  // levels of its 1st to 6th Photon Blast (order: g_mag_pb_order in data.c)
#define CFG_MAG_TIER_LV               { 10, 60, 160 }              // its name turns green, yellow, red at these levels
#define CFG_MAG_TURN_RATE             16.0f       // how fast it turns, radians a second
#define CFG_MAG_FOLLOW                22.0f       // how closely it follows you (higher = tighter)

// Run options a MAG unlocks: Skip, then the levels of the 1st to 4th
#define CFG_MAG_SKIP_LV               10          // Skip, every MAG
#define CFG_MAG_UNLOCKS { \
    /*                     Reroll                  Rare reroll (red box)   Banish            */ \
    /* Farlla         */ { {  20,  50,  95, 155 }, {  65, 110, 140, 170 }, {  35,  80, 125, 180 } }, \
    /* Estlla         */ { {  20,  35,  80, 125 }, {  65, 110, 140, 170 }, {  50,  95, 155, 180 } }, \
    /* Golla          */ { {  20,  35,  80, 125 }, {  50,  95, 140, 170 }, {  65, 110, 155, 180 } }, \
    /* Pilla          */ { {  20,  65,  95, 125 }, {  50, 110, 140, 170 }, {  35,  80, 155, 180 } }, \
    /* Leilla         */ { {  20,  50,  95, 140 }, {  35,  80, 125, 170 }, {  65, 110, 155, 180 } }, \
    /* Mylla & Youlla */ { {  20,  65,  95, 155 }, {  35,  80, 125, 170 }, {  50, 110, 140, 180 } } }


// =====================================================================================================================
// 12  MATERIALS
// =====================================================================================================================
// Effect of each one used
#define CFG_MAT_POWER                 0.05f       // weapon and trap damage
#define CFG_MAT_MIND                  0.05f       // technique damage (androids: trap damage)
#define CFG_MAT_HP                    8           // max HP
#define CFG_MAT_DEF                   0.025f      // less damage taken
#define CFG_MAT_EVADE                 0.025f      // dodge
#define CFG_MAT_LUCK                  0.02f       // crit and rare chance
#define CFG_MAT_TP                    0.02f       // area (its text is in data.c)
// Price of the next one = base price (g_mats in data.c) x MULT x GROWTH ^ how many you own
#define CFG_MAT_COST_MULT             0.5f
#define CFG_MAT_COST_GROWTH           1.35f


// =====================================================================================================================
// 13  DROPS AND REWARDS
// =====================================================================================================================
// Picking things up
#define CFG_PICKUP_RADIUS             60.0f       // your reach (the Mag unit adds to it)
#define CFG_PICKUP_MAGNET_SPEED       380.0f      // speed of a pickup flying to you

// Meseta. A drop = MIN + 0 to RAND-1
#define CFG_MESETA_GAIN               0.6f        // every meseta drop, x this
#define CFG_ENEMY_MESETA_CHANCE       0.10f       // chance per kill (+ half your luck)
#define CFG_ENEMY_MESETA_MIN          2           // an enemy's drop (x the difficulty's reward)
#define CFG_ENEMY_MESETA_RAND         4
#define CFG_CRATE_MESETA_MIN          10          // a crate's drop
#define CFG_CRATE_MESETA_RAND         20
#define CFG_BOSS_MESETA_MULT          50          // a boss's drop, x this
#define CFG_YELLOWBOZE_MESETA         1.25f       // Yellowboze: meseta from kills, x this
#define CFG_MESETA_CHOICE             30          // the "Meseta" choice on level-up and in red boxes
#define CFG_MESETA_SKIP               18          // Skip on level-up
#define CFG_MAXED_MESETA              10          // a level-up with nothing left to level: this meseta ...
#define CFG_MAXED_HP                  0           //   ... and this HP

// PSO reward tokens (only when PSO started the game)
#define CFG_PSSP_PER_TOKEN            20          // hidden counters per token (1 per 1,000 meseta, 5 to 12 for a clear)

// Field crates
#define CFG_CRATE_EVERY_MIN           18.0f       // a new one every MIN ...
#define CFG_CRATE_EVERY_RAND          10.0f       //   ... + 0 to RAND seconds (12 on the map at most)
#define CFG_CRATE_MONOMATE            0.03f       // chance of a monomate in it ...
#define CFG_CRATE_TELEPIPE            0.035f      //   ... a telepipe ...
#define CFG_CRATE_SCAPE               0.02f       //   ... a Scape Doll; otherwise meseta
#define CFG_CELL_CHANCE               0.028f      // chance of a MAG cell (one a run at most)

// Monomates. The chances per kill and per crate are scaled by your HP
#ifndef CFG_ENEMY_MONOMATE
#define CFG_ENEMY_MONOMATE            0.001f      // chance per kill ...
#endif
#define CFG_ENEMY_MONOMATE_LUCK       0.0017f     //   ... + luck x this
#define CFG_MONOMATE_FULL_HP_MULT     0.7f        // at full HP: x this, rising evenly to ...
#define CFG_MONOMATE_LOW_HP_MULT      1.5f        //   ... x this ...
#define CFG_MONOMATE_LOW_HP_FRAC      0.35f       //   ... at this share of your max HP and below
#define CFG_MONOMATE_COOLDOWN         25.0f       // after you pick one up, none drops for this long
#define CFG_MONOMATE_HEAL             0.35f       // it restores this share of your max HP ...
#define CFG_MONOMATE_HEAL_MIN         30          //   ... but never less than this many HP
#ifndef CFG_MONOGRINDER_CHANCE
#define CFG_MONOGRINDER_CHANCE        0.12f       // chance that it also levels one of your items (MONOGRINDER)
#endif
// Per difficulty, x both chances (on top of the class numbers below)
//                                    Normal     Hard       Very Hard  Ultimate
#define CFG_MONOMATE_DIFF_MULT        { 1.0f,      1.3f,      1.6f,      2.0f }
// Per class, x both chances
//                                  HUmar HUnewearl HUcast HUcaseal RAmar RAmarl RAcast RAcaseal FOmar FOmarl FOnewm FOnewearl
#define CFG_MONOMATE_CLASS_MULT    { 1.0f, 1.0f,     2.0f,  2.0f,    1.0f, 1.0f,  2.0f,  2.0f,    1.0f, 1.0f,  1.0f,  1.0f }

// Telepipes
#define CFG_ENEMY_TELEPIPE            0.0006f     // chance per kill (crates: see above)
#define CFG_TELEPIPE_COOLDOWN         45.0f       // none for this long at the start and after one dropped or was used
#define CFG_TELEPIPE_LATE_SECS        120.0f      // after this long without one the chance is ...
#define CFG_TELEPIPE_LATE_MULT        2.0f        //   ... x this
#define CFG_TELEPIPE_XP_LEVELS        3           // when the EXP on the field is worth this many levels it is ...
#define CFG_TELEPIPE_XP_BOOST         2.0f        //   ... x this (on top)
#define CFG_TELEPIPE_ARM_SECS         0.8f        // a fresh one works only after this
#define CFG_TELEPIPE_WARP_MIN         220.0f      // the warp takes you MIN ...
#define CFG_TELEPIPE_WARP_MAX         420.0f      //   ... to MAX away
#define CFG_TELEPIPE_INVULN           1.0f        // and you can't be hit for this long

// Red boxes: how many levels, and who drops them
#define CFG_REDBOX_LV2                0.60f       // chance of a 2nd level (+ luck) ...
#define CFG_REDBOX_LV3                0.50f       //   ... and then of a 3rd (+ luck)
#define CFG_HILDEBEAR_REDBOX          0.35f       // Hildebear, Grass Assassin, Garanz, Dark Belra: chance of a box (+ luck)

// Red boxes per run. When you are behind these numbers a runner (Al Rappy, Pouilly Slime, Sinow Gold, La Dimenian) comes.
// They are the most you can get, not what every run gives: a runner that gets away may take its box with it. The boss's
// box, and everything after END, comes on top. tools/redboxtest.js measures them.
//                                      Forest     Cave       Mine       Ruins
#define CFG_REDBOX_EARLY              { 12,        12,        14,        14 }  // boxes from START to SPLIT
#define CFG_REDBOX_LATE               { 4,         4,         5,         6 }   // boxes from SPLIT to END
#define CFG_REDBOX_START              60          // time of the run: 1:00
#define CFG_REDBOX_SPLIT              480         //   8:00
#define CFG_REDBOX_END                900         //   15:00
#define CFG_REDBOX_LUCK               0.5f        // + your luck x this on both numbers
#define CFG_REDBOX_LEAD               20.0f       // runners come this much ahead of the plan
#define CFG_REDBOX_RUNNERS            2           // near you at once, at most ...
#define CFG_REDBOX_GAP                8.0f        //   ... and this long from one to the next
#define CFG_REDBOX_AGAIN              0.15f       // one got away: chance of another one if you chased it ...
#define CFG_REDBOX_AGAIN_IDLE         0.60f       //   ... and if you didn't
#define CFG_REDBOX_CHASE_SECS         2.0f        //   chased = you followed it for this long
#define CFG_SINOWGOLD_BLINK           2.2f        // Sinow Gold: time between blinks when you are close ...
#define CFG_SINOWGOLD_TIRE            0.3f        //   ... + this per second it has been there
// After END, and in the Forest's Rappy rush (x4), runners are plain luck
#define CFG_ALRAPPY_CHANCE            0.02f       // a Rappy is an Al Rappy ...
#define CFG_ALRAPPY_LUCK              0.02f       //   ... + luck x this


// =====================================================================================================================
// 14  APPEARANCES
// =====================================================================================================================
// Play time with a character for each next one
#define CFG_COS_BODY_SECS             270         // costumes, android body colours
#define CFG_COS_HAIR_SECS             240         // hairstyles, android heads, hair colours
#define CFG_COS_FACE_SECS             120         // faces, skin tones
#define CFG_MAG_COLOR_SECS            420         // MAG colours (time with that MAG equipped)
#define CFG_COS_UNLOCK_SECS           180         // the old shared clock: read once from old saves, don't change
// Price = X*x + Y2*y*y + XY*x*y^XY_POW (x = how many there are of that kind, y = how many you have)
#define CFG_UNLOCK_COST_X             150
#define CFG_UNLOCK_COST_Y2            1
#define CFG_UNLOCK_COST_XY            1
#define CFG_UNLOCK_COST_XY_POW        2


// =====================================================================================================================
// 15  LOOK
// =====================================================================================================================
// Windows
#define CFG_UI_TEAL                   0           // 0 = navy blue, 1 = PSO's teal
#define CFG_UI_SCANLINE               105         // scanlines, 0-256 (higher = darker)
#define CFG_UI_VIGNETTE               190         // dark window edges, 0-256
#ifndef CFG_TEASE_BRIGHT
#define CFG_TEASE_BRIGHT              80          // preview of a locked appearance: brightness, 0-256 ...
#endif
#ifndef CFG_TEASE_SAT
#define CFG_TEASE_SAT                 150         //   ... and colour, 0-256
#endif
#define CFG_WHEEL_ROWS                2           // PC: rows a list moves per mouse wheel notch

// Ragol, the planet on the title and the main menu: seconds for one full turn (higher = slower)
#define CFG_RAGOL_TURN                419.0f      // land and water
#define CFG_RAGOL_CLOUDS              203.0f      // clouds

// HUD and numbers
#define CFG_HP_TRAIL_HOLD             0.25f       // HP bar: what you lost or healed shows this long ...
#define CFG_HP_TRAIL_SLIDE            0.25f       //   ... then slides away in this time
#define CFG_NUM_MERGE                 0.25f       // hits on the same enemy within this time add up to one damage number

// In the field
#define CFG_PLAYER_STRIDE             85.0f       // distance per run cycle (higher = slower legs)
#define CFG_RUINS_LOOK                2           // Ruins: 2 = calmer ground, 1 = brighter enemies, 0 = neither
#define CFG_FBOX_ALT_ONE_IN           3           // 1 in N Forest crates has PSO's other texture
#ifndef CFG_CARRIER_HL_RED
#define CFG_CARRIER_HL_RED            0           // outline of enemies that carry a red box: 0 = gold, 1 = red
#endif
#ifndef CFG_SHADOW_PREPASS
#define CFG_SHADOW_PREPASS            1           // 1 = all shadows under all characters (faster), 0 = each under its own
#endif


// =====================================================================================================================
// 16  SOUND
// =====================================================================================================================
// Music and effects volume of a new save, 0-10
#define CFG_XBOX_DEFAULT_VOLUME       10
#define CFG_PC_DEFAULT_VOLUME         3


// =====================================================================================================================
// 17  VIDEO
// =====================================================================================================================
// Xbox output (set the TV or xemu to 16:9)
#ifndef CFG_XBOX_HD
#define CFG_XBOX_HD                   1           // 1 = 720p with component cables, else 480p; 2 = always 720p, 0 = always 480p
#endif
#define CFG_XBOX_VIDEO_W              720         // 480p width: 720 (sharper) or 640
#define CFG_XBOX_SQUEEZE_LINEAR       1           // 480p: 1 = smooth, 0 = crisp (columns shimmer when the camera moves)
#define CFG_XBOX_VSYNC                1           // 1 = no tearing, 0 = old single-buffer path. 720p and the GPU need 1
#define CFG_XBOX_GPU_PRESENT          1           // 1 = show frames through the GPU (smooth in xemu), 0 = CPU page flip

// PC (the frame rate limit is in Options > System)
#define CFG_PC_VSYNC                  1           // 1 = no tearing, 0 = plain window surface

// GPU drawing: 1 = on (the CPU takes over if it can't start), 0 = CPU only. PC tests: RS_GPU=1 / RS_GPU=0 overrides it
#ifndef CFG_XBOX_GPU
#define CFG_XBOX_GPU                  1           // needs CFG_XBOX_GPU_PRESENT
#endif
#ifndef CFG_PC_GPU
#define CFG_PC_GPU                    1           // needs CFG_PC_VSYNC
#endif
#define CFG_XBOX_GPU_OVERLAP          1           // 1 = the CPU builds the next frame while the GPU draws, 0 = one after the other

// GPU limits (memory)
#define CFG_GPU_XBOX_MAX_VERTS        32768       // vertices a frame (4 per quad, 20 bytes each); more are dropped
#define CFG_GPU_PC_MAX_VERTS          262144
#define CFG_GPU_XBOX_ATLAS_PAGES      40          // sprite pages, 256 KB each, taken as needed
#define CFG_GPU_PC_ATLAS_PAGES        96
#define CFG_GPU_XBOX_PAGES            2           // text and icon pages, 2 MB each
#define CFG_GPU_PC_PAGES              6
#define CFG_XBOX_GPU_RESERVE_KB       4096        // the Xbox always keeps this much memory free

// Speed display (frame times, memory): 0 = never, 1 = both sticks together / F3 on PC, 2 = on from the start
#ifndef CFG_PERF_OVERLAY
#define CFG_PERF_OVERLAY              1
#endif

#endif
