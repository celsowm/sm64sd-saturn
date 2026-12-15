#include "dialogue.h"

typedef struct {
    uint16_t msg;
    const char* text;
} dialogue_entry_t;

static const dialogue_entry_t s_dialogue[] = {
    {0x083, "You there, with the mustache! You're\njust in time. I never thought I'd\nsay this, but... I'm banking on your\nmustache to save us! The Big Bob-omb\non the mountaintop has taken the\nPower Star. He's turned our meadow\ninto a battlefield. We need you to\nretrieve it!\n\nYou see, the evil Big Bob-omb has a\nsharp gray mustache. But we Bob-omb\nBuddies are silky smooth. Maybe\nyou'll appeal to his furrier--I\nmean, friendlier--side. And you've\ngot hands to throw him around. We,\nsadly, do not. Help us!"},
    {0x087, "Hmmm. Your name sounds familiar. Oh\nyeah, someone named Yoshi was\nlooking for you. Did you find him?"},
    {0x08F, "We're peace-loving Bob-ombs, so we\ndon't use cannons. But if you'd like\nto blast off, we don't mind. Help\nyourself. We'll prepare all of the\ncannons in this course for you to\nuse. Bon voyage."},
    {0x090, "Ready for blastoff! Come on, hop\ninto the cannon! You can reach the\nfloating island by using the\ncannons. In Standard Mode, use the\nD-Pad to aim, then press A to fire!\nWhile in flight, you can grab trees."},
    {0x094, "You must fight with honor! It's\nagainst the rules to throw the king\nout of the ring!"},
    {0x096, "I'm the Big Bob-omb, baron of all\nblasting matter, king of ka-booms\nworldwide! Look at my splendid\nmustache. It's fit for a king! Ho\nho!\n\nYour mustache makes you look like\nthe peasant you are. What a sad\nlittle thing. If you want the Power\nStar, you must defeat me in battle.\nHa Ha Ha! But there's no way I'd\never lose to a puny mustache like\nthat."},
    {0x09A, "Ow! That hurts! Your throwing aim is\nstill way off, but you're pretty\nstrong.\n\nI've always wanted a servant like\nyou..."},
    {0x14A, "Hi! I'll prepare the cannon for you!"},
    {0x14B, "Ready for blastoff! Come on, hop\ninto the cannon!"},
    {0x14E, "I never would have thought that you\nwere such a fashion plate. I see red\ncaps just like that around here a\nlot lately."},
    {0x15B, "We're peace-loving red Bob-ombs, the\nBob-omb Buddies. We don't like\nexplosions at all. We aren't blast-\nhappy like the black Bob-ombs! We\njust can't help how we look. Some of\nus can sense where red coins are.\nSee, look at the map below. Isn't\nthat something? Mm hmmm! When you're\nlooking for Stars with 'red coins'\nin their names, our buddies will be\nwaiting somewhere. Please talk to\nthem."},
    {0x15C, "Hello! Please take a look at the map\nbelow. Memorized it? If you are\nlost, please talk to me again."},
    {0x15D, "Whoa! You've collected quite a few\nred coins, huh? Well done!\n\nPlease take a look at the map below."},
    {0x15E, "That's great! You only have 1 red\ncoin left! Please take a good look\nat the map below."},
    {0x15F, "Awesome! You've collected all 8 red\ncoins... You don't look it, but you\nsure are a quick learner. There's\nnothing left for me to help you\nwith. But I'm always up for a\npleasant chat."},
};

const char* sm64ds_dialogue_text(uint16_t msg) {
    for (uint32_t i = 0; i < sizeof(s_dialogue) / sizeof(s_dialogue[0]); ++i)
        if (s_dialogue[i].msg == msg) return s_dialogue[i].text;
    return (const char*)0;
}

uint8_t sm64ds_dialogue_lines(uint16_t msg) {
    const char* text = sm64ds_dialogue_text(msg);
    uint8_t lines = 1;
    if (!text) return 0;
    for (const char* p = text; *p; ++p)
        if (*p == '\n') ++lines;
    return lines;
}

uint8_t sm64ds_dialogue_pages(uint16_t msg) {
    const uint8_t lines = sm64ds_dialogue_lines(msg);
    return lines ? (uint8_t)((lines + SM64DS_DIALOGUE_LINES_PER_PAGE - 1) /
                              SM64DS_DIALOGUE_LINES_PER_PAGE)
                 : 0;
}

const char* sm64ds_dialogue_line(uint16_t msg, uint8_t line) {
    const char* text = sm64ds_dialogue_text(msg);
    if (!text) return (const char*)0;
    for (uint8_t i = 0; i < line; ++i) {
        while (*text && *text != '\n') ++text;
        if (!*text) return (const char*)0;
        ++text;
    }
    return *text ? text : (const char*)0;
}
