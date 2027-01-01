// enemies.cpp - the enemy catalog. All flavour text is English source; the i18n layer translates it.
#include "enemies.h"

namespace {
const ActOption CHECK_ACT = {"Check", "See the enemy's stats.", nullptr, nullptr};

const EnemyDef kDefs[] = {
    // ------------------------------------------------------------------ bosses
    {EnemyType::TORIEL, "TORIEL", 40, 6, 2, 150, 1, 0, C(226, 202, 255), false, false, 0, {}, 0, 0,
     nullptr, nullptr, nullptr, nullptr, 1, 0.f},
    {EnemyType::PAPYRUS, "PAPYRUS", 26, 6, 3, 220, 2, 1, C(255, 140, 124), false, false, 0, {}, 0, 0,
     nullptr, nullptr, nullptr, nullptr, 2, 0.f},
    {EnemyType::SANS, "SANS", 999, 1, 1, 9999, 3, 2, C(136, 212, 255), false, false, 0, {}, 0, 0,
     nullptr, nullptr, nullptr, nullptr, 0, 1.9f},

    // ------------------------------------------------------------------ Ruins
    {EnemyType::FROGGIT, "FROGGIT", 16, 3, 5, 4, 1, 10, C(150, 224, 128), true, true, 2,
     {CHECK_ACT,
      {"Compliment", "Say something nice.", nullptr,
       "* You tell FROGGIT it looks lovely today.\n* It didn't understand you, but it seems happy anyway."},
      {}},
     1, 3,
     "* FROGGIT - ATK 3 DEF 5\n* Life is difficult for this enemy.\n* It hops nervously, waiting for a kind word.",
     "* You complimented FROGGIT.\n* FROGGIT ribbits softly and lets you pass.",
     "* You tried to spare FROGGIT.\n* It keeps hopping in your way. (Try COMPLIMENT.)",
     "* You hopped away from FROGGIT. Ribbit...",
     0, 0.95f},

    {EnemyType::WHIMSUN, "WHIMSUN", 10, 2, 2, 3, 1, 11, C(238, 226, 190), true, true, 2,
     {CHECK_ACT,
      {"Console", "Try to comfort it.", nullptr,
       "* You tell WHIMSUN that it's okay.\n* WHIMSUN sniffles, then smiles a tiny bit."},
      {}},
     1, 2,
     "* WHIMSUN - ATK 2 DEF 2\n* This monster is too sensitive to fight.\n* It flutters weakly, on the verge of tears.",
     "* You consoled WHIMSUN.\n* It wipes its eyes and flutters aside.",
     "* You tried to spare WHIMSUN.\n* It is still too frightened. (Try CONSOLE.)",
     "* You slipped away while WHIMSUN was sniffling.",
     0, 0.9f},

    {EnemyType::LOOX, "LOOX", 24, 4, 3, 6, 1, 12, C(196, 160, 240), true, true, 2,
     {CHECK_ACT,
      {"Don't Pick On", "Tell it to stop picking on you.",
       "* You tell LOOX to stop picking on you.\n* LOOX: ...Sorry. I didn't mean to.",
       "* You tell LOOX again.\n* LOOX: I said I'm sorry! ...We can be friends."},
      {}},
     2, 4,
     "* LOOX - ATK 4 DEF 3\n* Don't pick on him.\n* Family name: Eyewalker.\n* He keeps squinting at you.",
     "* You stood up to LOOX.\n* LOOX: ...Fine. Truce. You're okay, I guess.",
     "* You tried to spare LOOX.\n* He still eyes you warily. (Try DON'T PICK ON twice.)",
     "* You walked away before LOOX could pick on you again.",
     0, 0.95f},

    {EnemyType::VEGETOID, "VEGETOID", 22, 4, 4, 7, 1, 13, C(214, 236, 178), true, true, 2,
     {CHECK_ACT,
      {"Dinner", "Share your vegetables.", nullptr,
       "* You agree to eat your greens.\n* VEGETOID beams: \"Eat your greens!\""},
      {}},
     1, 3,
     "* VEGETOID - ATK 4 DEF 4\n* Defends the earth.\n* It insists that fresh greens are the key to a healthy SOUL.",
     "* You promised VEGETOID you would eat your greens.\n* It bows, satisfied, and steps aside.",
     "* You tried to spare VEGETOID.\n* It refuses until you agree to finish your vegetables. (Try DINNER.)",
     "* You tiptoed away while VEGETOID was watering itself.",
     0, 0.95f},

    {EnemyType::MIGOSP, "MIGOSP", 14, 3, 2, 5, 1, 14, C(160, 210, 120), true, true, 2,
     {CHECK_ACT,
      {"Dance", "Dance along with it.", nullptr,
       "* You dance with MIGOSP.\n* MIGOSP taps its feet to the beat, grinning."},
      {}},
     1, 3,
     "* MIGOSP - ATK 3 DEF 2\n* It seems evil, but it is only with the wrong crowd.\n* When alone, it loves to dance.",
     "* You danced with MIGOSP.\n* It waves its antennae happily and lets you go.",
     "* You tried to spare MIGOSP.\n* It pretends not to notice you. (Try DANCE.)",
     "* You scurried away from MIGOSP.",
     0, 0.9f},

    {EnemyType::MOLDSMAL, "MOLDSMAL", 18, 3, 3, 4, 1, 15, C(240, 214, 130), true, true, 2,
     {CHECK_ACT,
      {"Imitate", "Wiggle like Moldsmal.", nullptr,
       "* You wiggle like MOLDSMAL.\n* MOLDSMAL wiggles back. A perfect conversation."},
      {}},
     1, 2,
     "* MOLDSMAL - ATK 3 DEF 3\n* A lump of mold.\n* It communicates entirely by wiggling.",
     "* You wiggled at MOLDSMAL.\n* It wobbles contentedly and oozes aside.",
     "* You tried to spare MOLDSMAL.\n* It just sits there, wobbling. (Try IMITATE.)",
     "* You slid away from MOLDSMAL. It did not notice.",
     0, 0.9f},

    // ------------------------------------------------------------------ Snowdin
    {EnemyType::SNOWDRAKE, "SNOWDRAKE", 26, 5, 3, 9, 2, 16, C(170, 224, 255), true, true, 2,
     {CHECK_ACT,
      {"Laugh", "Laugh at its pun.", nullptr,
       "* You laugh at SNOWDRAKE's pun.\n* SNOWDRAKE: Ha! I knew you'd warm up to me! ...Get it? Warm?"},
      {}},
     1, 4,
     "* SNOWDRAKE - ATK 5 DEF 3\n* This teen bird is making snow puns.\n* \"Snow problem!\" ...It clearly wants a reaction.",
     "* You laughed at SNOWDRAKE's joke.\n* It puffs up its icy feathers, deeply pleased.",
     "* You tried to spare SNOWDRAKE.\n* It keeps cracking jokes to get your attention. (Try LAUGH.)",
     "* You left while SNOWDRAKE was practising a new pun.",
     0, 0.95f},

    {EnemyType::ICECAP, "ICECAP", 28, 6, 4, 11, 2, 17, C(156, 214, 255), true, true, 2,
     {CHECK_ACT,
      {"Steal Hat", "Steal its ice cap.", nullptr,
       "* You steal ICECAP's hat.\n* ICECAP: HEY! GIVE IT BACK! ...Actually, I feel lighter without it."},
      {}},
     1, 4,
     "* ICECAP - ATK 6 DEF 4\n* This monster is freezing.\n* Its prized ice cap hides a shy little face.",
     "* You stole ICECAP's hat, then gave it back.\n* ICECAP giggles and lets you pass.",
     "* You tried to spare ICECAP.\n* It hides behind its cap and puffs cold air at you. (Try STEAL HAT.)",
     "* You slipped away, leaving ICECAP shivering in place.",
     0, 0.95f},

    {EnemyType::JERRY, "JERRY", 20, 3, 1, 3, 2, 18, C(150, 208, 200), true, true, 2,
     {CHECK_ACT,
      {"Chat", "Make small talk.",
       "* You make small talk with JERRY.\n* JERRY: Oh, for sure. Anyway, how's your day been?",
       "* You chat with JERRY again.\n* JERRY: You're a good listener. I think we're friends now."},
      {}},
     2, 3,
     "* JERRY - ATK 3 DEF 1\n* The weakest monster in Snowdin.\n* Likes to talk about absolutely anything.",
     "* You heard JERRY out.\n* JERRY: You're a good listener. I think we're friends now!",
     "* You tried to spare JERRY.\n* He still has so much to tell you. (Try CHAT twice.)",
     "* You excused yourself while JERRY was taking a breath.",
     0, 0.9f},

    {EnemyType::DOGGO, "DOGGO", 30, 6, 4, 16, 2, 19, C(214, 232, 248), true, true, 2,
     {CHECK_ACT,
      {"Pet", "Pat the doggy.",
       "* You pet DOGGO on the head.\n* DOGGO: HELLO? IS SOMEONE THERE? I CAN'T SEE YOU WHEN YOU STOP MOVING!",
       "* You pet DOGGO again.\n* DOGGO: ...HUH? WHO'S A GOOD HUMAN? YOU ARE!"},
      {}},
     1, 4,
     "* DOGGO - ATK 6 DEF 4\n* Cannot see what does not move.\n* A blue guard dog who carries two small blades.",
     "* You stood very still, then patted DOGGO.\n* DOGGO: ...HUH? WHO'S A GOOD HUMAN? YOU ARE!",
     "* You tried to spare DOGGO.\n* He is staring right past you. (Try PET.)",
     "* You crept away. DOGGO is still scanning the snow.",
     0, 0.95f},

    {EnemyType::LESSERDOG, "LESSER DOG", 22, 5, 2, 12, 2, 20, C(236, 240, 248), true, true, 2,
     {CHECK_ACT,
      {"Pet", "Give the dog some love.",
       "* You pet LESSER DOG.\n* Its neck stretches up a little. It wants more.",
       "* You pet LESSER DOG again.\n* Its neck stretches way up! It seems very satisfied."},
      {}},
     2, 4,
     "* LESSER DOG - ATK 5 DEF 2\n* A teenage dog with a very excitable neck.\n* It wants to be petted.",
     "* You pet LESSER DOG.\n* Its neck stretches up happily, and it trots aside.",
     "* You tried to spare LESSER DOG.\n* It keeps nudging your hand for more pets. (Try PET twice.)",
     "* You backed away while LESSER DOG was chasing its tail.",
     0, 0.95f},
};

const EnemyType kRuinsPool[] = {
    EnemyType::FROGGIT, EnemyType::WHIMSUN, EnemyType::LOOX,
    EnemyType::VEGETOID, EnemyType::MIGOSP, EnemyType::MOLDSMAL
};
const EnemyType kSnowdinPool[] = {
    EnemyType::SNOWDRAKE, EnemyType::ICECAP, EnemyType::JERRY,
    EnemyType::DOGGO, EnemyType::LESSERDOG
};
} // namespace

const EnemyDef& enemyDef(EnemyType t) {
    for (const auto& d : kDefs) {
        if (d.type == t) return d;
    }
    return kDefs[0];
}

const EnemyType* enemyPool(bool snowdin, int& count) {
    if (snowdin) {
        count = (int)(sizeof(kSnowdinPool) / sizeof(kSnowdinPool[0]));
        return kSnowdinPool;
    }
    count = (int)(sizeof(kRuinsPool) / sizeof(kRuinsPool[0]));
    return kRuinsPool;
}
