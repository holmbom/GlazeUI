// linux_trash.cpp — PAPPERSKORGEN (`gfx::moveToTrash`) efter freedesktops
// Trash-specifikation 1.0, samma korg som skrivbordets filhanterare visar.
//
// Egen kod och inte `gio trash`: gio finns inte på varje skrivbord, och ett
// program som startas svarar inte på om posten verkligen flyttades.
//
// Posten FLYTTAS med rename och kopieras aldrig, så korgen måste ligga i
// samma filsystem: hemmets korg för det som ligger där, annars monteringens
// egen (`.Trash/<uid>` eller `.Trash-<uid>` i dess rot). Går ingendera svarar
// vi false och posten står orörd — aldrig en permanent radering.

#include <cerrno>
#include <cstring>
#include <ctime>
#include <cstdlib>
#include <filesystem>
#include <string>

#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>

#include "../drop_util.h"   // uriFromPath — procentkodningen
#include "gfx/platform.h"

namespace gfx {

namespace {

namespace fs = std::filesystem;

// En korgmapp är VÅR: en riktig katalog (ingen länk) med oss som ägare. Den
// skapas med 0700 när den saknas.
bool ownDirectory(const std::string& p)
{
    if (::mkdir(p.c_str(), 0700) != 0 && errno != EEXIST)
        return false;
    struct stat st{};
    return ::lstat(p.c_str(), &st) == 0 && S_ISDIR(st.st_mode) &&
           st.st_uid == ::getuid();
}

std::string homeTrash()
{
    const char* data = std::getenv("XDG_DATA_HOME");
    std::string bas;
    if (data && data[0] == '/')
        bas = data;
    else if (const char* hem = std::getenv("HOME"); hem && hem[0] == '/')
        bas = std::string(hem) + "/.local/share";
    else
        return {};
    std::error_code ec;
    fs::create_directories(bas, ec);
    return ownDirectory(bas + "/Trash") ? bas + "/Trash" : std::string();
}

// Roten av filsystemet `dev` som `p` ligger i.
std::string topDirectory(fs::path p, dev_t dev)
{
    struct stat st{};
    while (p.has_relative_path() &&
           ::lstat(p.parent_path().c_str(), &st) == 0 && st.st_dev == dev)
        p = p.parent_path();
    return p.string();
}

std::string volumeTrash(const std::string& topp)
{
    const std::string uid = std::to_string(::getuid());
    const std::string rot = topp == "/" ? topp : topp + "/";
    // Den gemensamma korgen gäller bara med klibbig bit och utan länk —
    // annars kan någon annan ha lagt den där.
    struct stat st{};
    if (::lstat((rot + ".Trash").c_str(), &st) == 0 && S_ISDIR(st.st_mode) &&
        (st.st_mode & S_ISVTX) && ownDirectory(rot + ".Trash/" + uid))
        return rot + ".Trash/" + uid;
    return ownDirectory(rot + ".Trash-" + uid) ? rot + ".Trash-" + uid
                                               : std::string();
}

bool writeAll(int fd, const std::string& s)
{
    std::size_t skrivet = 0;
    while (skrivet < s.size()) {
        const ssize_t n = ::write(fd, s.data() + skrivet, s.size() - skrivet);
        if (n < 0 && errno == EINTR)
            continue;
        if (n <= 0)
            return false;
        skrivet += static_cast<std::size_t>(n);
    }
    return true;
}

} // namespace

bool moveToTrash(const std::string& path)
{
    std::error_code ec;
    fs::path        full = fs::absolute(path, ec).lexically_normal();
    if (path.empty() || ec)
        return false;
    if (!full.has_filename())   // ett avslutande snedstreck
        full = full.parent_path();
    struct stat post{};
    if (!full.has_filename() || ::lstat(full.c_str(), &post) != 0) {
        log("moveToTrash: posten finns inte (%s)", path.c_str());
        return false;
    }

    std::string korg = homeTrash();
    std::string sparad = full.string();   // Path= i hemmets korg: absolut
    struct stat st{};
    if (korg.empty() || ::stat(korg.c_str(), &st) != 0 ||
        st.st_dev != post.st_dev) {
        const std::string topp = topDirectory(full, post.st_dev);
        korg = volumeTrash(topp);
        // …och relativ mot roten i en monterings, som kan monteras om på en
        // annan plats.
        sparad = "/" + full.lexically_relative(topp).string();
    }
    if (korg.empty() || !ownDirectory(korg + "/files") ||
        !ownDirectory(korg + "/info")) {
        log("moveToTrash: ingen papperskorg för %s", path.c_str());
        return false;
    }
    std::string kodad =
        drop::uriFromPath(sparad, false).substr(std::strlen("file://"));
    if (sparad != full.string())
        kodad.erase(0, 1);

    const std::time_t nu = std::time(nullptr);
    std::tm           lokal{};
    ::localtime_r(&nu, &lokal);
    char tid[32] = {};
    std::strftime(tid, sizeof tid, "%Y-%m-%dT%H:%M:%S", &lokal);
    const std::string info =
        "[Trash Info]\nPath=" + kodad + "\nDeletionDate=" + tid + "\n";

    // Infofilen FÖRST och med O_EXCL: den reserverar namnet (specifikationen),
    // så två program aldrig tar samma.
    const std::string namn = full.filename().string();
    for (int n = 1; n < 10000; ++n) {
        const std::string i = n == 1 ? namn : namn + "." + std::to_string(n);
        const std::string infofil = korg + "/info/" + i + ".trashinfo";
        const std::string mål     = korg + "/files/" + i;
        const int fd = ::open(infofil.c_str(),
                              O_WRONLY | O_CREAT | O_EXCL | O_CLOEXEC, 0600);
        if (fd < 0) {
            if (errno == EEXIST)
                continue;
            log("moveToTrash: %s (%s)", std::strerror(errno), path.c_str());
            return false;
        }
        const bool skriven = writeAll(fd, info);
        ::close(fd);
        const bool upptagen = ::lstat(mål.c_str(), &st) == 0;
        if (skriven && !upptagen && ::rename(full.c_str(), mål.c_str()) == 0)
            return true;
        const int fel = errno;
        ::unlink(infofil.c_str());
        if (upptagen)
            continue;   // en post utan infofil — nästa namn
        log("moveToTrash: %s (%s)", std::strerror(fel), path.c_str());
        return false;
    }
    return false;
}

} // namespace gfx
