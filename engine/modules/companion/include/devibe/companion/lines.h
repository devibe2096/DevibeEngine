#pragma once
// Lines of talk: building what is sent to the LLM (the prompt), reading the reply while it is
// still arriving, and built-in lines for when no LLM is running.

#include <string>

#include "devibe/companion/memory.h"
#include "devibe/companion/persona.h"

namespace devibe::companion {

// What the character "really did" for an action. The game picks one and the LLM only tells it in
// its own words: when the LLM made up the deed too, it mixed up who did what. {p} = the player.
std::string pickDeed(int action, Rng& rng);

// The character sheet for the LLM, rebuilt every time from personality, mood and memory (so the
// upbringing shows in how it talks). The player is called "相手" in the instructions: "あなた"
// would be taken as the LLM itself.
std::string systemPrompt(const std::string& name, const std::string& playerName, const Persona& persona,
                         const Memory& memory, const std::string& query, int turn);
std::string actRequest(const std::string& name, int action, const std::string& deed);
std::string reactRequest(const std::string& name, int action, const std::string& deed, float playerReward);
// Added for free talk: how to answer. pendingAction >= 0 also tells what was just done.
std::string chatRules(const std::string& name, const std::string& playerName, int pendingAction, const std::string& deed);

// The "reply" text out of JSON that is still arriving (shown before the whole answer is there).
std::string extractPartialReply(const std::string& jsonSoFar);
// A rough tone (-1..1) from the words alone, without an LLM.
float guessTone(const std::string& text);
// The LLM's tone, helped by the rough guess when the LLM says 0 (small models answer 0 even to
// clearly angry words).
float settleTone(float llmTone, const std::string& text);

std::string fallbackAct(const std::string& playerName, int action, const std::string& deed);
std::string fallbackReact(const std::string& name, float playerReward, Rng& rng);
std::string fallbackChat(const std::string& name, float tone, Rng& rng);

}  // namespace devibe::companion
