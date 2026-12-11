#pragma once
#include <cstdint>
#include <memory>
#include <string>

#include "glaze_ipc/error.h"
#include "glaze_ipc/process.h"

// INTERNT OS-lager för `Process` (Networkings `sys.h`-form): en
// implementation per OS i process_win.cpp och process_posix.cpp. Blockerande
// och utan trådar — fasaden (process.cpp) väntar i sin egen.

namespace glaze::ipc::sys {

// Den startade processen. Windows: processen och jobbet; POSIX: pid, som också
// är gruppens id. Destruktorn släpper handtagen respektive skördar zombien.
struct Child;
struct ChildDeleter {
    void operator()(Child* c) const;
};
using ChildPtr = std::unique_ptr<Child, ChildDeleter>;

// Starta. Programmet slås upp (`findProgram`), argumenten valideras.
Result<ChildPtr> spawn(const ProcessStartInfo& info);

// Blockerar tills processen avslutats och svarar slutkoden (−1 okänd, skälet i
// `notice`). POSIX: `waitid(WNOWAIT)` — zombien SKÖRDAS INTE här, så gruppens id
// kan inte återanvändas innan `killTree` körts; det görs av destruktorn.
int waitExit(Child& c, std::string& notice);

// Döda hela kedjan, hårt. Trådsäker mot `waitExit`.
void killTree(Child& c);

std::int64_t processId(const Child& c);

} // namespace glaze::ipc::sys
