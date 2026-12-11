#pragma once
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <functional>
#include <map>
#include <memory>
#include <mutex>
#include <optional>
#include <set>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

#include <gfx/camera.h>
#include <gfx/geom2d.h>
#include <gfx/geom3d.h>
#include <gfx/mat4.h>
#include <gfx/scene.h>

#include "clip.h"
#include "glaze/canvas/shape.h"
#include "glaze/canvas/style3d.h"
#include "glaze/widget.h"
#include "glaze/widgets/canvas.h"   // DrawOrder

// INTERN — ritytans LAGER. Det `glaze::Canvas` äger:
// lagren, formerna och deras CPU-geometri i KÖRNINGAR och CHUNKAR. GPU-kopian
// bor per FÖNSTER i `CanvasResources` (resources.h), som synkar mot
// chunkarnas ändringslogg.
//
// MODELLEN:
//   SceneData   ritytans lager i ordning.
//   LayerData   formerna (ShapeEntry, index = det publika indexet) och
//               körningarna de byggts till.
//   RunData     en KÖRNING: på varandra följande delar med samma nyckel
//               (program, enhet, gradient, bild, font) — det som delar
//               rit-anropens uniformer. Line/Fill/Image bär CPU-chunkar;
//               Glyph (text och markörer) bär bara formerna, för texten
//               byggs mot FÖNSTRETS atlas (resources.cpp).
//   ChunkData   ≤ 65 536 vertex med ETT origo i double (RTC) — ETT
//               rit-anrop. Världens AABB för gallringen, och en ÄNDRINGSLOGG
//               som fönstren laddar upp ur.
//
// ORDNINGEN (`DrawOrder`):
//   Strict  formens index ÄR målarordningen. En ny körning börjar vid varje
//           nyckelbyte, och inom en körning börjar en ny chunk när formen
//           ligger för långt från chunkens origo (`kChunkCell`) — ordningen
//           bevaras exakt, precisionen likaså.
//   ByKind  bilderna, ytorna, linjerna och texten i den ordningen, var för
//           sig grupperade på nyckel och sedan SPATIALT i rutor om
//           `kChunkCell` världsenheter. Inom ett slag ritas formerna ruta
//           för ruta — få rit-anrop, men två överlappande former i olika
//           rutor ritas i rutornas ordning och inte i indexordning.
//
// BORTTAGNINGEN degenererar formens index (DÖD data — ingen ny geometri, bara
// indexintervallet laddas upp igen); när mer än en fjärdedel av lagrets index
// är döda KOMPAKTERAS lagret: allt byggs om ur de levande formerna.
//
// I RYMDEN: formerna med höjd blir Line3- och
// Glyph3-delar, chunkarna har origo och låda i xyz, och lagret har en
// PLACERING och ett RENDERLÄGE (style3d.h). Ritningen är delad i tre —
// `prepareLayers` (allt som laddar upp), `drawGround` (markens geometri
// och/eller etiketter) och `drawWorld` (World-lagren med djup) — så att
// 3D-målet (target3d.h) kan lägga dem i sin ordning, medan 2D-vägen anropar
// förberedelsen och `drawGround(All)` i ett svep.

namespace glaze {

class CanvasResources;
struct Ctx;

namespace detail {

struct HitGrid;        // hit_index.h — träffprovets rutnät, byggt lat per lager
struct TerrainIndex;   // drape.cpp — terrängens rutnät, byggt lat per scen

// SPATIAL GRUPPERING: rutans sida i världsenheter, och samtidigt det längsta
// avstånd en form får ligga från sin chunks origo i Strict. Felet i en vertex
// är ≈ |punkt − origo| · 2⁻²⁴ — vid SWEREF ger rutans diagonal (5,8 km)
// ≈ 0,35 mm (< 0,1 px vid 100 px/m). Världsenheten förutsätts
// vara rimlig: meter, px, mm. En värld i GRADER behöver en egen projektion.
inline constexpr double kChunkCell = 4096.0;

// Andelen döda index som utlöser kompakteringen.
inline constexpr double kCompactDeadShare = 0.25;

// VYERNA: huvudvyn är vy 0 — ritytan själv — och
// del-vyerna (style3d.h `View`) är 1, 2 … i `Canvas::addView`s ordning. Ett
// lager ritas i vyerna i sin `LayerData::views`.
inline constexpr int kMainView = 0;
// ETIKETTPLACERINGENS PLATS för en bild ur `Canvas::renderToBitmap`: bilden
// har sin egen kamera och placerar sina etiketter för sig, så skärmens
// placering (träffprovet, toningen) står orörd (`PaintContext::labelSlot`).
inline constexpr int kBitmapLabels = -1;
// …och för en ritytas lager ritade på en annan yta (`Painter::drawCanvas`).
inline constexpr int kPageLabels = -2;

// Vad en del ritas med — och slagens ordning i ByKind: linjerna i rymden
// efter de plana, och texten i rymden efter den plana — text överst.
// FÖREMÅLEN I RYMDEN är Mesh (meshar, ytor i rymden och
// instanser) och Points (punkter), efter ytorna och före linjerna: det
// ogenomskinliga först, linjerna och texten över. HELSKÄRMSPASSEN
// (`Shape::screenPass`) står först — de ritas först i bildrutan (target3d.h
// steg 1), oavsett ordningen.
enum class PartKind : std::uint8_t { Pass, Image, Fill, Mesh, Points, Line,
                                     Line3, Glyph, Glyph3 };

gfx::MeshProgram programOf(PartKind k);

// Föremålsslagen (Mesh, Points) — körningen bär formerna (`RunData::objects`)
// och fönstret håller dem residenta (scene3d.h), som glyfslagen bär sina.
// Passens körning bär också sina former i `objects`, men är inget föremål:
// de har ingen data att hålla resident.
inline bool isObjectKind(PartKind k)
{
    return k == PartKind::Mesh || k == PartKind::Points;
}

// Linjeslagen (Line, Line3) — konturens uniformer gäller dem — och
// glyfslagen (Glyph, Glyph3), som byggs per fönster och är etiketter.
inline bool isLineKind(PartKind k)
{
    return k == PartKind::Line || k == PartKind::Line3;
}
inline bool isGlyphKind(PartKind k)
{
    return k == PartKind::Glyph || k == PartKind::Glyph3;
}

// Det som delas av ETT rit-anrops uniformer och bindningar.
struct RunKey {
    PartKind     kind = PartKind::Line;
    Unit         unit = Unit::Px;     // Line: bredden; Glyph: storleken
    bool         gradient = false;    // Line/Fill: färgen är anropets
    Paint        paint;               //   …och den här (bara vid gradient)
    ImageSource  image;               // Image; Glyph: markörernas bild
    float        opacity = 1.0f;      // Image
    // Image: FÄRGJUSTERINGEN (shape.h `ImageStyle`) — anropets
    // uniformer (build.h `imageUniforms`), som opaciteten.
    float        saturation = 1.0f, contrast = 1.0f, brightness = 1.0f;
    std::uint8_t font = 0;            // Glyph: 0 = markörer, annars 1 + familj
    // Line: konturens UNIFORMER — spetsgränsen (förvalet för andra skarvar
    // än spetsiga, så de delar körning) och strecken (`makeDash`s form, med
    // mönstrets enhet; skalan sätts per rit-anrop, build.h `strokeUniforms`).
    float          miterLimit = 4.0f;
    gfx::SceneDash dash;
    Unit           dashUnit = Unit::Px;
    // Glyph: LIGGANDE text och markörer (`Alignment::Ground`) — en egen
    // körning, för i 3D-målet ligger de med marken (steg 2, och
    // i draperingen på terräng) och inte överst med etiketterna.
    bool           ground = false;
    // Glyph: GOLVET OCH TAKET för en em på skärmen — anropets
    // uniformer (`SceneUniforms::glyphMinPx`/`glyphMaxPx`, build.h
    // `glyphLimits`), som strecken; värdet ≤ 0 eller icke-ändligt = ingen.
    Length         minSize, maxSize;

    bool operator==(const RunKey& o) const;
};

// Ett nytt id ur scenens löpnummer (chunkarnas, körningarnas, lagrens) —
// globalt och atomiskt, återanvänds aldrig.
std::uint64_t nextSceneId();

// FNV-1a, 64 bitar — cachenycklarna: draperingens innehåll och markstämpel,
// terrängens region (drape.cpp) och scenens låda (`sceneBox`). En nyckel per
// fråga, inget delat tillstånd.
struct KeyHash {
    std::uint64_t h = 14695981039346656037ull;
    void          mix(std::uint64_t v)
    {
        for (int i = 0; i < 8; ++i) {
            h ^= (v >> (8 * i)) & 0xffu;
            h *= 1099511628211ull;
        }
    }
    void mix(double v)
    {
        std::uint64_t b = 0;
        std::memcpy(&b, &v, sizeof b);
        mix(b);
    }
};

// ---- ÖGONBLICKSBILDEN OCH LIVSTECKNEN
//
// Ritytan RITAR ALDRIG ur de data den bygger i: `publishScene` ger en
// ögonblicksbild — ett eget skal med egna lager- och körningsnoder, som DELAR
// chunkarna och formplatserna med byggaren. Det som delas är FRYST
// (`frozen`): byggaren skriver aldrig i en fryst chunk eller formplats utan
// KOPIERAR den först (`writable…` i scene.cpp) — samma id, samma livstecken,
// ändringsloggen med — så ritningen, som kan gå i en annan tråd, läser data
// som aldrig ändras under den.
//
// Kopiorna är samma SAK som originalet, så fönstrets resurser nycklas på id
// och lever på nodens LIVSTECKEN (`life`), som kopiorna delar: en post släpps
// när det sista exemplaret av noden dött, aldrig för att en kopia byttes ut.
using Life = std::shared_ptr<const char>;
Life newLife();
// Väljer konstruktorn som gör en nod till en ögonblicksbild.
struct SnapshotTag {};
// Formplatsens livstecken: när det dör stegas `shapeEntryDeaths()` —
// fönstrens residens (residency.h) letar döda platser bara när talet ändrats.
Life newEntryLife();

// En form i ett lager — delad mellan lagrets lista och Glyph-körningen den
// ritas i (som läser den när fönstret bygger texten), eller Mesh- och
// Points-körningen. `id` är FORMPLATSENS: det
// överlever `setShape` och ombyggnaden, så fönstrets residens kan rita den
// gamla meshen på platsen tills den nya är uppladdad (scene3d.h).
struct ShapeEntry {
    // FORMEN SOM DEN RITAS: en etiketts texter är UPPLÖSTA till literaler
    // (`Shape::withResolvedText`), så ritningen aldrig rör språkbutiken.
    Shape         shape;
    // Formen som appen gav den — bara för en form med ÖVERSATT text (ett
    // id), annars tom: `Canvas::shape` svarar med den, och språkbytet
    // (`touchText`) löser upp den på nytt.
    std::shared_ptr<const Shape> source;
    bool          alive = true;   // false efter borttagning — körningen hoppar över den
    std::uint64_t id    = nextSceneId();
    // FORMENS VERSION på platsen — stegas av varje `setShape`
    // (`replaceShapeAt`), så det som nycklas på platsen och läser formen
    // (lådan nedan, terrängens region i drape.cpp) ser att den bytts.
    std::uint64_t version = 0;
    Life          life    = newEntryLife();
    // Delad med en ögonblicksbild — skrivs aldrig mer (se ovan). UI-trådens.
    bool          frozen  = false;
    // FÖREMÅLETS LÅDA (`objectBox(entry)`) räknad med formens
    // och meshens version (`MeshData::version` — `setPositions`) — en cache,
    // därför `mutable`, läst och skriven under platsens lås (scene.cpp
    // `nodeLock`): byggaren och ritningen delar platsen.
    mutable std::optional<Box3> box;
    mutable std::uint64_t       boxVersion = 0, boxMesh = 0;
    mutable bool                boxCached  = false;

    // Formen med appens texter (`source`, annars `shape`).
    const Shape& original() const { return source ? *source : shape; }
};

// Hur många formplatser som dött i processen — atomiskt, växer bara.
std::uint64_t shapeEntryDeaths();

// FÖREMÅLETS LÅDA för platsens form — build.h `objectBox(form)`, räknad om
// bara när formen eller meshens lägen ändrats (scenens låda, terrängens
// rutnät, draperingarna och skymmarnas ordning frågar den). Tom som
// `objectBox(form)`. Svaret är ett VÄRDE: cachen delas av byggaren och
// ritningen och läses under ett lås.
std::optional<Box3> objectBox(const ShapeEntry& entry);

// En chunk: CPU-geometrin och ändringsloggen (GPU-kopian är per fönster).
struct ChunkData {
    ChunkData();

    const std::uint64_t id;   // globalt, återanvänds aldrig — en kopia bär samma
    Life                life = newLife();
    // Delad med en ögonblicksbild — skrivs aldrig mer; byggaren kopierar
    // chunken före nästa skrivning (`ShapeEntry` ovan). UI-trådens.
    bool                frozen = false;
    PartKind            kind = PartKind::Line;
    double              originX = 0.0, originY = 0.0;
    double              originZ = 0.0;   // Line3 (2D-slagen ligger på z = 0)
    std::vector<gfx::LineVertex>  lines;
    std::vector<gfx::LineVertex3> lines3;   // Line3
    std::vector<gfx::FillVertex>  fills;
    std::vector<gfx::ImageVertex> images;
    std::vector<std::uint32_t>    indices;

    // Världens AABB över chunkens punkter (i z bara för Line3 — de plana
    // slagen har z = 0), och den största halva bredden i körningens enhet
    // (gallringens skärmmarginal; i världsenheter för en linje vars bredd är
    // i världen — den läggs då på AABB:n i stället).
    double minX = 0.0, minY = 0.0, maxX = 0.0, maxY = 0.0;
    double minZ = 0.0, maxZ = 0.0;
    bool   hasBox = false;
    float  margin = 0.0f;

    // ÄNDRINGSLOGGEN: varje ändring stegar `version` och antecknas; ett
    // fönster som synkat till version v laddar upp ändringarna efter v om
    // loggen räcker dit (v ≥ `base`), annars hela chunken. Högst
    // `kMaxChanges` ändringar — sedan ger den upp sin äldre halva.
    struct Change {
        std::uint64_t version = 0;
        std::size_t   vtxFrom = 0, vtxCount = 0;   // vertex att ladda upp
        std::size_t   idxFrom = 0, idxCount = 0;   // index att ladda upp
    };
    static constexpr std::size_t kMaxChanges = 32;
    std::uint64_t       version = 1;
    std::uint64_t       base    = 1;
    std::vector<Change> changes;

    std::size_t vertexCount() const;
    std::size_t vertexSize() const;   // byte per vertex
    const void* vertexData() const;
    void        note(std::size_t vtxFrom, std::size_t vtxCount,
                     std::size_t idxFrom, std::size_t idxCount);
    // Lådan växer med [x0, x1] × [y0, y1] × [z0, z1] (z bara för Line3).
    void        grow(double x0, double y0, double x1, double y1,
                     double z0 = 0.0, double z1 = 0.0);
};

struct RunData;

// Var en forms geometri ligger — för borttagningen och ersättningen på plats:
// chunken är `run->chunks[chunk]` (platsen och inte en pekare — byggaren byter
// ut en fryst chunk mot en kopia på samma plats). `part` är delens index i
// formens `partKeys` (en del som inte rymdes i en chunk har flera bitar);
// `dead` är indexen i intervallet som redan är döda (en ersättning på plats
// med färre index fyller ut resten).
struct Piece {
    RunData*     run   = nullptr;
    std::size_t  chunk = 0;
    std::uint8_t part  = 0;
    std::size_t  vtxFrom = 0, vtxCount = 0;
    std::size_t  idxFrom = 0, idxCount = 0;
    std::size_t  dead = 0;
};

struct RunIndex;   // run_index.h

struct RunData {
    RunData();
    RunData(const RunData& o, SnapshotTag);   // bildens nod

    const std::uint64_t id;   // globalt — fönstrets textbygge nycklas på det
    Life                life = newLife();
    RunKey              key;
    DrawOrder           order = DrawOrder::Strict;   // lagrets, när den skapades

    // Line/Fill/Image: chunkarna i ritordning. Strict fyller den sista; ByKind
    // har en "svans" per ruta (`cells`: ruta → index i `chunks`).
    std::vector<std::shared_ptr<ChunkData>>         chunks;
    std::map<std::pair<long long, long long>, std::size_t> cells;

    // Glyph och Glyph3: formerna i ordning — fönstret bygger dem mot sin
    // atlas — och ANKARNAS låda i världen (växer med varje form, krymper
    // inte vid borttagning — som chunkarnas): scenens låda (`sceneBox`).
    std::vector<std::shared_ptr<ShapeEntry>> glyphShapes;
    std::uint64_t glyphVersion = 1;   // stegas vid varje ändring av texten
    double        minX = 0.0, minY = 0.0, minZ = 0.0;
    double        maxX = 0.0, maxY = 0.0, maxZ = 0.0;
    bool          hasBox = false;

    // Mesh och Points: FÖREMÅLEN i ordning — fönstret
    // håller deras data residenta och ritar dem (scene3d.h). Lådan ovan gäller
    // inte dem: en mesh kan ändra sina lägen efter tillägget, så scenens låda
    // räknas ur föremålen när den behövs. Pass: HELSKÄRMSPASSEN i
    // ordning.
    std::vector<std::shared_ptr<ShapeEntry>> objects;
    // FÖREMÅLENS ÄNDRINGSLOGG för körningen — platsen i `objects` för varje
    // föremål som lagts till, bytts eller tagits bort, med lagrets
    // `shapesVersion` efter ändringen; reglerna är lagrets logg
    // (`LayerData::objectChanges`). Körningens index läser den.
    struct ObjectChange {
        std::uint64_t version = 0;
        std::uint32_t index   = 0;
    };
    std::vector<ObjectChange> objectChanges;
    std::uint64_t             objectChangesBase = 0;

    // DET RUMSLIGA INDEXET över chunkarna och föremålen (run_index.h) — en
    // cache byggd vid den första frågan, därför `mutable`; läst och bytt
    // under körningens lås (scene.cpp `nodeLock`).
    mutable std::shared_ptr<RunIndex> index;
};

// En form i lagret och var dess geometri byggdes. Indexet i `LayerData::
// slots` ÄR formens publika index. Platserna i körningarnas listor
// (`glyphPos`, `objectPos`) står kvar till nästa ombyggnad — en borttagen
// form ligger kvar där som död.
struct ShapeSlot {
    std::shared_ptr<ShapeEntry> entry;
    std::vector<Piece>          pieces;              // Line/Fill/Image
    RunData*                    glyphRun = nullptr;  // Glyph-körningen
    RunData*                    objectRun = nullptr; // Mesh/Points/Pass-körningen
    std::size_t                 glyphPos  = 0;       // platsen i `glyphShapes`
    std::size_t                 objectPos = 0;       // platsen i `objects`
};

// ETT KLIPP SOM DATA — ritytans (`SceneData::clip`) och varje lagers
// (`LayerData::clip`). `enabled` false = inget klipp (förvalet och
// `resetClip`); true med tomma `polygons` = allt bortklippt (`setClips({})`).
// `version` stegas av VARJE sättare som ändrar något av fälten — etiketternas,
// draperingens och 3D-målets nycklar läser den, aldrig ytorna själva.
// `content` är klippets innehåll — maskernas nyckel.
struct ClipState {
    ClipSpace                 space   = ClipSpace::World;
    bool                      enabled = false;
    std::vector<Polygon>  polygons;
    // Går ytan att fylla? En per yta, räknad av sättaren (clip.h
    // `clipPolygonValid`) — maskerna, etiketterna och träffprovet läser den.
    std::vector<std::uint8_t> valid;
    // Ytans nyckel (clip.h `polygonKey`), en per yta och parallell med
    // `polygons`, räknad av sättaren tillsammans med `valid`.
    std::vector<std::uint64_t> keys;
    // INNEHÅLLET: en hash över rymden, antalet RITADE ytor och deras `keys`
    // (clip.h `revalidateClip`). Lika innehåll är lika mask, oavsett vilket
    // lager klippet sitter på, och maskens nyckel bär det i stället för
    // hörnen (clip.h `refineClip`).
    std::uint64_t             content = 0;
    // YTORNA SOM ÄGT VÄRDE (clip.h `ClipSnapshot`) — polygonerna och deras
    // giltighet, kopierade av sättaren (`revalidateClip`). Maskerna och
    // klippets kedja i 3D-målet läser dem, så en ritning ser samma ytor också
    // om appen ändrar klippet under den.
    std::shared_ptr<const ClipSnapshot> snapshot;
    // VERSIONEN ur scenens löpnummer, ny vid varje ändring: lika version är
    // lika klipp i hela processen. Den är stämpeln för etiketterna,
    // draperingen och 3D-målet, som läser den i stället för ytorna.
    std::uint64_t             version = nextSceneId();
};

struct LayerCpu;   // cpu_bytes.cpp

struct LayerData {
    LayerData();
    LayerData(const LayerData& o, SnapshotTag);   // bildens nod

    const std::uint64_t id;
    Life                life = newLife();
    TrText              name;
    bool                visible   = true;
    float               opacity   = 1.0f;
    double              minZoom   = 0.0;   // 0 = obegränsat
    double              maxZoom   = 0.0;
    bool                collision = true;  // etiketterna kolliderar
    bool                snap      = true;  // hörnen och kanterna träffas
    DrawOrder           order     = DrawOrder::Strict;
    // I RYMDEN (style3d.h): var lagret ligger i 3D-målet
    // och dess renderläge — och hur många av formerna som har höjd, det
    // `LayerPlacement::Auto` avgörs på (räknas vid varje ändring och vid
    // ombyggnaden).
    LayerPlacement      placement = LayerPlacement::Auto;
    RenderState         state;
    std::size_t         shapes3D  = 0;
    // HELSKÄRMSPASSEN i lagret — räknade som `shapes3D`; ett pass
    // tar ritytan till 3D-målet men ändrar inte lagrets placering.
    std::size_t         passes    = 0;
    // MARKENS INNEHÅLL — de former som MÅLAS PÅ MARKEN när lagret är ett
    // Ground-lager (`paintsGround`), räknade som `shapes3D`: markdjupet
    // (target3d.h steg 3) ritas bara när ett ritat Ground-lager har någon.
    std::size_t         groundShapes = 0;
    // VYERNA lagret ritas i (`Canvas::setLayerViews`):
    // sorterade och unika, huvudvyn från start. Tom = ingen vy.
    std::vector<int>    views{kMainView};
    // MÅLARENS PLATS (`Canvas::setLayerPainter`): ritytans
    // `onPaintLayer` ritas i lagret, efter dess former (`LayerPaint` nedan).
    bool                painter = false;
    // KLIPPET (`Canvas::setLayerClips`) — se `ClipState` nedan.
    ClipState           clip;

    std::vector<ShapeSlot>                slots;
    std::vector<std::shared_ptr<RunData>> runs;   // i ritordning

    // FORMERNAS VERSION — stegas av varje ändring av formerna (tillägg,
    // borttagning, ersättning, ombyggnad). Träffprovets rutnät
    // byggs lat ur formerna och gäller bara för den version det byggdes ur.
    std::uint64_t            shapesVersion = 1;
    std::shared_ptr<HitGrid> hit;
    // FÖREMÅLENS ÄNDRINGSLOGG: platsen (körningens id och platsen i den) för
    // varje föremål som lagts till, bytts eller tagits bort, med lagrets
    // `shapesVersion` efter ändringen. Varje ändring med version >
    // `objectChangesBase` finns i loggen; den som behandlat lagret till en
    // version ≥ basen läser bara de nyare, annars går den igenom alla
    // föremål. En ombyggnad av lagret tömmer loggen och flyttar basen.
    struct ObjectChange {
        std::uint64_t version = 0;
        std::uint64_t run     = 0;
        std::uint32_t index   = 0;
    };
    static constexpr std::size_t kMaxObjectChanges = 4096;
    std::vector<ObjectChange>    objectChanges;
    std::uint64_t                objectChangesBase = 0;
    // Lagrets CPU-original (`sceneCpuBytes`, cpu_bytes.cpp) — en cache för
    // den version den räknades ur, därför `mutable`.
    mutable std::shared_ptr<LayerCpu> cpu;
    // TEXTENS VERSION — stegas av `touchText` (språkbytet), som bygger om
    // glyfkörningarna utan att formerna ändrats: draperingens markstämpel
    // (drape.cpp) läser den bredvid `shapesVersion`.
    std::uint64_t            textVersion = 1;

    // Det döda — kompakteringens mått. Index för Line/Fill/Image, former för
    // Glyph-körningarna (deras text byggs om ur formerna i fönstret) och för
    // föremålens körningar.
    std::size_t totalIndices = 0;
    std::size_t deadIndices  = 0;
    std::size_t totalGlyph   = 0;
    std::size_t deadGlyph    = 0;
    std::size_t totalObjects = 0;
    std::size_t deadObjects  = 0;
    bool        dirty        = false;   // byggs om före nästa ritning

    // ÖGONBLICKSBILDENS NOD för lagret (`publishScene`), och det den togs
    // ur: formernas och textens version. Ett oförändrat lager lämnar samma
    // nod till nästa bild. Byggarens — tom i en nod som själv är en bild.
    std::shared_ptr<LayerData> published;
    std::uint64_t              publishedShapes = 0, publishedText = 0;
};

// ETT EGET PROGRAM på ritytan (`Canvas::addProgram`):
// beskrivningen, dess VERSION — ett id ur scenens löpnummer, nytt vid varje
// `addProgram`/`setProgram`/`setPrograms` — och ett LIVSTECKEN: fönstrets
// kompilerade kopia (resources.h) är nycklad på versionen och släpps i
// `trim` när livstecknet dött (programmet ersatt eller borttaget, ritytan
// riven), så den överlever aldrig en ändring av källan.
struct ProgramSlot {
    Program                     program;
    std::uint64_t               version = nextSceneId();
    std::shared_ptr<const char> life    = std::make_shared<const char>();
};

struct SceneData {
    SceneData();
    SceneData(const SceneData& o, SnapshotTag);   // bildens skal

    const std::uint64_t                     id;
    Life                                    life = newLife();
    std::vector<std::shared_ptr<LayerData>> layers;
    bool                                    yUp = false;   // bildernas uv
    // De egna programmen i `addProgram`s ordning — namnen unika.
    std::vector<ProgramSlot>                programs;
    // Programnamnen vars RESERV redan loggats (en gång per rityta och namn,
    // scene3d.cpp) — EN mängd för ritytan, delad av byggaren och varje
    // ögonblicksbild, läst och skriven under skalets lås (`nodeLock`).
    std::shared_ptr<std::set<std::string>>  fallbackLogged =
        std::make_shared<std::set<std::string>>();
    // MINNESBUDGETEN (`Canvas::setMemoryBudget`): bilderna och
    // draperingarna ritytan ritar, i byte; 0 = `App::canvasMemoryBudget()`.
    std::size_t                             memoryBudget = 0;
    // RITYTANS KLIPP (`Canvas::setClips`) — bakgrunden, rutnätet, lagren och
    // `onPaint`/`onPaintLayer`; etiketterna på ankaret (labels.cpp). Overlayn,
    // kanten, fokusringen och barnen klipps inte av det.
    ClipState                               clip;
    // EN OGILTIG KLIPPYTA (`Canvas::setInvalidClip`) — ritytans, lagrens och
    // målarens klipp.
    InvalidClip                             invalidClip = InvalidClip::Show;
    // Ritytan RITAR just nu (en ritning av dess lager, overlayn eller en
    // bild) — `Painter::drawCanvas` ritar inte en rityta i sin egen ritning.
    // UI-trådens, och en loggcache-lik markering, därför `mutable`.
    mutable bool                            painting = false;
    // LAGRENS MÄNGD — stegas av varje sättare i canvas.cpp
    // som ändrar lagrens mängd, ordning, synlighet, placering eller vyer
    // (`addLayer`, `setLayers`, `removeLayer`, `moveLayer`,
    // `setLayerVisible`, `setLayerPlacement`, `setLayerViews`). Terrängens
    // rutnät (drape.cpp) prövar den, meshernas generation och Terrain-lagrens
    // `shapesVersion` i O(1) per höjdfråga. Del-vyernas omnumrering
    // (`removeView`, `setViews`) stegar den inte — scenens låda läser därför
    // vyerna själv.
    std::uint64_t                           layerSetVersion = 1;
    // SCENENS LÅDA PER VY (`sceneBox`) med sin nyckel — en cache, `mutable`
    // som `fallbackLogged`.
    struct BoxCache {
        int                 view = kMainView;
        std::uint64_t       key  = 0;
        std::optional<Box3> box;
    };
    mutable std::vector<BoxCache>           boxCache;
    // CPU-ORIGINALENS BYTE (`sceneCpuBytes`) med sin nyckel — en cache,
    // `mutable` som lådans.
    struct CpuCache {
        std::uint64_t key   = 0;
        std::size_t   bytes = 0;
        bool          valid = false;
    };
    mutable CpuCache                        cpuCache;
    // TERRÄNGENS RUTNÄT (drape.cpp) — byggt lat av höjdfrågan och
    // regionnyckeln, ombyggt när det blivit inaktuellt.
    mutable std::shared_ptr<TerrainIndex>   terrainIndex;

    // DEN SENASTE ÖGONBLICKSBILDEN (`publishScene`) och det dess skal togs
    // ur — byggarens; tom i ett skal. Cacherna ovan följer med från bild till
    // bild.
    std::shared_ptr<SceneData>              published;
};

// Markerar ritytan som ritande så länge objektet lever (`SceneData::painting`).
class PaintingScope {
public:
    explicit PaintingScope(const SceneData& s) : s_(s), prev_(s.painting)
    {
        s_.painting = true;
    }
    ~PaintingScope() { s_.painting = prev_; }
    PaintingScope(const PaintingScope&)            = delete;
    PaintingScope& operator=(const PaintingScope&) = delete;

private:
    const SceneData& s_;
    bool             prev_;
};

// Programmet med namnet, eller nullptr.
const ProgramSlot* findProgram(const SceneData& scene, const std::string& name);

// ---- BYGGET (scene.cpp)

// Lägger formen sist i lagret och bygger dess geometri (inkrementellt).
void appendShape(LayerData& layer, Shape s, bool yUp);
// Tar bort formen på index `i` (DÖD data; över `kCompactDeadShare` märks
// lagret för kompaktering, som sker före nästa ritning).
void removeShapeAt(LayerData& layer, std::size_t i);
// Ersätter formen på index `i` — på plats om den nya ryms där den gamla låg,
// annars byggs lagret om.
void replaceShapeAt(LayerData& layer, std::size_t i, Shape s, bool yUp);
// Bygger om hela lagret ur de levande formerna (setShapes, kompaktering,
// ordningsbyte, y-riktningen).
void rebuildLayer(LayerData& layer, bool yUp);
// Ersätter ALLA former (setShapes): lagret byggs på en gång före nästa
// ritning.
void assignShapes(LayerData& layer, std::vector<Shape> shapes);
// Glyph-körningarnas text ska byggas om i fönstren (språkbyte) — lagrets
// `textVersion` stegas, `shapesVersion` inte (formerna står kvar). De
// översatta etiketterna löses upp på nytt.
void touchText(LayerData& layer);

// ---- ÖGONBLICKSBILDEN (scene.cpp)

// SCENEN SOM DEN ÄR NU, att rita ur — UI-tråden. De märkta lagren byggs om
// först. Skalet och lagrens och körningarnas noder är bildens egna; chunkarna
// och formplatserna delas med byggaren och FRYSES. Ett lager som inte ändrats
// sedan förra bilden lämnar samma nod, och en scen där ingenting ändrats samma
// skal — bilden kostar det som ändrats, inte scenens storlek. Bilden bär inga
// formlistor (`LayerData::slots`) och inget träffrutnät: ritningen går över
// körningarna.
std::shared_ptr<SceneData> publishScene(SceneData& scene);

// LAGRETS LEVANDE FÖREMÅL — meshar, ytor i rymden, instanser och punkter —
// ur körningarna, i deras ordning. Det ritningen går över i stället för
// formlistan, som en ögonblicksbild inte bär.
std::vector<std::shared_ptr<ShapeEntry>> liveObjects(const LayerData& layer);

// Låset för en nods cacher (formplatsens låda, körningens index, skalets
// lådor) — nodens id väljer ett av ett fast antal lås. Byggaren och
// ritningen delar noderna, och en bild kan ritas av två trådar (en rityta
// ritad på en annan ytas sida).
std::mutex& nodeLock(std::uint64_t id);

// EN RENDER-TEXTUR I EN FORM: dess målning är appens kod med fönstrets Ctx,
// så den hämtas ur fönstrets bildcache — i UI-tråden. I renderingstrådens
// resurser (`CanvasResources::threaded`) går det inte: där antecknas det
// (`refuseTexture`) och svaret är nullptr, och den som lämnade jobbet ritar om
// i UI-tråden. `c` är ritningens Ctx.
gfx::Image* textureOf(CanvasResources* res, const Ctx* c, const ImageSource& src);

// ---- PLACERINGEN (style3d.h)

// Lagrets placering med Auto avgjord: World med någon form i rymden, annars
// Ground. Terrain står kvar (det ritas som World tills draperingen finns).
LayerPlacement effectivePlacement(const LayerData& layer);
// Har ritytan ett SYNLIGT World- eller Terrain-lager? Ett av villkoren för
// 3D-målet (canvas.h).
bool hasWorldLayer(const SceneData& scene);
// Har ritytan ett helskärmspass i ett synligt lager? Också ett av
// villkoren för 3D-målet.
bool hasScreenPass(const SceneData& scene);
// Ritas lagret i vyn?
bool layerInView(const LayerData& layer, int view);
// MÅLAS formen PÅ MARKEN i ett Ground-lager? Allt utom ett helskärmspass och
// en STÅENDE etikett eller markör (text och markörer utan `Alignment::Ground`
// ritas överst, steg 5 — de är inte marken). `LayerData::groundShapes`
// räknar dem.
bool paintsGround(const Shape& shape);
// Har lagret något som målas på marken? Ritningens (`prepareLayers` —
// markdjupet, target3d.h steg 3) och träffprovets (canvas.cpp) EN fråga: ett
// tomt Ground-lager — ritytans lager 0 finns alltid — gör ingen mark.
bool paintsGround(const LayerData& layer);
// Scenens låda i världen över de synliga lagren i VYN — chunkarnas och
// etikettankarnas lådor (de plana slagen på z = 0). Tom för en tom scen.
// 3D-kamerans klipplan och kartkamerans djupintervall räknas ur den, så en
// del-vys lager (en navigeringskub vid origo) aldrig drar ut huvudvyns
// djupintervall över en SWEREF-karta — eller tvärtom. CACHAD per vy:
// nyckeln är varje lagers id, synlighet i vyn och
// `shapesVersion` och meshernas generation (mesh_data.h) — O(lager) per
// fråga i stället för O(föremål), för den frågas vid varje musrörelse,
// `castRay`, `hitTest` och `project`.
std::optional<Box3> sceneBox(const SceneData& scene, int view = kMainView);

// CPU-ORIGINALENS BYTE i scenen (cpu_bytes.cpp) — det ritytans konto räknar
// bredvid GPU-posterna (../memory_ledger.h `setAccountCpu`): meshernas
// strömmar och index, punktmolnens punkter, instansmängdernas rader, bildernas
// pixlar (formernas bilder och meshernas texturer) och lagrens chunkar. DATA
// SOM DELAS räknas EN gång, hur många former och lager som än bär den.
// Plockningens BVH räknas inte (en arbetstråd kan bygga den), och inte
// formernas egna punktlistor. CACHAD i scenen: nyckeln är varje lagers id och
// `shapesVersion`, meshernas generation och bildernas pixelgeneration
// (image_data.h), så den räknas om bara när något av det ändrats. UI-tråden.
std::size_t sceneCpuBytes(const SceneData& scene);

// LAGRETS RENDERLÄGE i fasadens form: etiketterna
// (`label`) skriver aldrig djup — de står upprätta, och en etiketts gloria och
// fyllning ligger på samma djup (gloria hade skymt fyllningen). Målaren
// (`Painter::setRenderState`) går samma väg.
gfx::RenderState gfxState(const RenderState& s, bool label);

// YTOR I SAMMA PLAN. Två ytor i samma plan har samma djup, och djuptestet
// avgör då vinnaren pixel för pixel ur avrundningen. Ett World-lager som
// testar och skriver djup (`coplanarPass`) ritas därför i TVÅ pass i
// 3D-målet: först bara djupet (`depthOnly`), sedan färgen (`coplanarColor`) —
// LessEqual utan skrivning, med ett litet FAST försprång mot ögat. Varje
// fragment inom försprånget från den närmaste ytan går då igenom, så där
// ytor ligger i samma plan vinner den som ritas SIST: en senare form över en
// tidigare, ett senare lager över ett tidigare. Försprånget växer inte med
// antalet ytor eller lager, så det som ligger längre bort syns aldrig igenom.
// Appens egen bias (`RenderState::depthBias`) ligger kvar i båda passen.
inline constexpr float kCoplanarBias  = 4.0f;   // djupformatets minsta steg
inline constexpr float kCoplanarSlope = 0.0625f;   // × primitivens djuplutning
bool        coplanarPass(const RenderState& s);
RenderState depthOnly(RenderState s);
RenderState coplanarColor(RenderState s);
// Läget för det som ritas EFTER en yta och ska ligga på den — en forms
// kontur, lagrets linjer och text efter dess meshar: samma läge med
// färgpassets försprång mot ögat. Lagret och målaren delar den.
RenderState coplanarAhead(RenderState s);
// Ett renderläge fasaden tar emot: varje uppräkning inom sina värden och
// biaserna ändliga — annars hade varje rit-anrop med det vägrats.
bool validRenderState(const RenderState& s);

// ---- RITNINGEN (scene.cpp)

// Det en ritning av ritytan delar: Ctx:t (renderer, bildcache, skala, mm),
// fönstrets resurser, världens och skärmens vy och tonen (inaktiverad yta).
//
// 3D-VYN är satt i 3D-målet och ALDRIG i 2D-vägen: med
// den går matriserna (`chunkMatrix`), gallringen och etiketternas projektion
// genom vyn, och `world` står kvar för det som mäts i KAMERANS MITT — skalan
// för text och markörer i världsenheter och strecken i px/mm (med en
// `Camera3D` är det skalan vid målet, camera_math `mapViewAt`).
//
// VYN: ritningen gäller vy `view` — bara lagren i den
// ritas (`LayerData::views`; ett lager utanför vyn hålls resident som ett
// utanför sitt zoomintervall) — och etiketterna placeras i `labelSlot`:
// vyns egen placering, eller bildens (`kBitmapLabels`), som ritar
// huvudvyns lager med sin egen kamera.
// BILDTAKTEN (frame_job.h `frameBudgetMs`): ETT STEG av en bild som ritas i
// flera. Ritytans FÖREMÅL i World-lagren är det som delas upp — allt annat
// ritas i passets första steg. Renderingstråden äger läget mellan stegen
// (render_loop.h), förberedelsen väljer stegets föremål (`prepareUploads`)
// och ritningen ritar de valda.
//
//   Priority  de föremål som inte ritats i passet, störst på skärmen först,
//             tills stegets kostnad är slut — påfyllningen under rörelse och
//             strax efter. Märkena (`stamps`, ett per plats i körningen)
//             säger vad passet redan ritat.
//   Sequence  föremålen i RITORDNING från `begin`, tills kostnaden är slut;
//             `end` är var steget slutade. Summan av stegen är exakt den
//             ordning en odelad bild ritas i.
//
// KOSTNADEN är trianglar, med ett tillägg per föremål (`kPaceObjectCost`) —
// ett rit-anrop kostar som många trianglar.
struct WorldPos {
    std::uint32_t layer = 0, run = 0, index = 0;
    friend bool operator<(const WorldPos& a, const WorldPos& b)
    {
        if (a.layer != b.layer)
            return a.layer < b.layer;
        if (a.run != b.run)
            return a.run < b.run;
        return a.index < b.index;
    }
};
inline constexpr WorldPos kWorldEnd{UINT32_MAX, UINT32_MAX, UINT32_MAX};
inline constexpr double   kPaceObjectCost = 16384.0;

struct FramePace {
    enum class Order : std::uint8_t { Priority, Sequence };
    Order  order  = Order::Priority;
    double budget = 0.0;    // stegets kostnad; ≤ 0 = allt som är kvar
    bool   first  = true;   // passets första steg: målet rensas, och allt
                            // som inte är föremål ritas
    // Priority: passets nummer och märkena per körning (körningens id).
    std::uint32_t epoch = 0;
    std::unordered_map<std::uint64_t, std::vector<std::uint32_t>>* stamps = nullptr;
    // Sequence: stegets början — och slutet, satt av förberedelsen.
    WorldPos begin{};
    WorldPos end = kWorldEnd;
    // SVARET: kostnaden steget ritade, och om passet därmed ritat allt som
    // syns.
    double spent    = 0.0;
    bool   complete = true;
    // Stegets kostnad tog slut före föremålen (annars är ett ofullständigt
    // steg ett som väntar på uppladdningar), och tiden då urvalet var gjort —
    // det dessförinnan beror inte på stegets kostnad.
    bool   cut = false;
    std::chrono::steady_clock::time_point selectedAt{};

    // Ritas körningen `run` i lagret `layer` — en som INTE är föremål — i
    // det här steget? Priority: i passets första steg. Sequence: i steget
    // vars intervall börjar vid eller före den och slutar efter den.
    bool drawsRun(std::uint32_t layer, std::uint32_t run) const
    {
        if (order == Order::Priority)
            return first;
        const WorldPos p{layer, run, 0};
        return !(p < WorldPos{begin.layer, begin.run, 0}) &&
               p < WorldPos{end.layer, end.run, 0};
    }
    // Avslutar steget lagret `layer` (lagrets målare ritas då)?
    bool finishesLayer(std::uint32_t layer) const
    {
        if (order == Order::Priority)
            return first;
        return begin.layer <= layer && layer < end.layer;
    }
};

struct PaintContext {
    const Ctx*       c   = nullptr;
    CanvasResources* res = nullptr;
    gfx::MapView     world;    // kameran
    gfx::MapView     screen;   // ritytans lokala logiska px
    double           zoom    = 1.0;   // kamerans, logiska px per världsenhet
    float            opacity = 1.0f;  // tonen — 1 − iconFade när inaktiverad
    std::optional<gfx::View3D> view3D;   // 3D-målets vy (se ovan)
    int              view      = kMainView;   // vyn som ritas (se ovan)
    int              labelSlot = kMainView;   // etikettplaceringens plats
    // LJUSET för meshar (`Canvas::setLighting`) — ritytans;
    // nullptr ritar med `Lighting`s förval.
    const Lighting*  lighting  = nullptr;
    // Scenen ritningen gäller — för klippets markyta (clip.cpp), som behöver
    // höjden scenen når. nullptr: marken z = 0.
    const SceneData* scene     = nullptr;
    // KLIPPET som gäller ritningen (clip.h): ritytans — och i ett lagers
    // ritning snittet med lagrets. Satt av den som förberett ritningen
    // (`prepareLayers`); målaren börjar i det.
    ClipScope        clip;
    // Bildtaktens steg (ovan) — nullptr: bilden ritas hel. Bara huvudvyn i
    // 3D-målet bär ett.
    FramePace*       pace = nullptr;
};

// LAGRETS MÅLARE: ritytans `onPaintLayer` för ett lager med
// `LayerData::painter`, anropad av `drawGround`/`drawWorld` i lagrens ordning
// efter lagrets former — med ritningens läge för lagret (tonen gånger lagrets
// opacitet), lagrets plats och, i ett World- eller Terrain-lager, dess
// renderläge som målarens start (nullptr på marken: inget djup, som lagrens
// former där). Den hör till huvudvyn och bilden, som `onPaint`.
using LayerPaint =
    std::function<void(PaintContext& f, int layer, const RenderState* state)>;

// Matrisen chunk-lokalt → pixelklipp för en chunk med origot (ox, oy, oz):
// 3D-vyns när den är satt, annars kartkamerans — med oz ≠ 0 förskjuten i z
// (en form i rymden ritad i 2D-vägen); med oz = 0 exakt kartkamerans matris.
gfx::Mat4d chunkMatrix(const PaintContext& f, double ox, double oy,
                       double oz = 0.0);

// Fysiska px per enhet för ett rit-anrop (pxPerWidthUnit): px = skalan, mm =
// skärmens täthet, world = kamerans skala i mitten (text och markörer).
float pxPerUnit(const PaintContext& f, const gfx::MapView& vy, Unit u);

// Syns världsrutan (med `marginPx` fysiska px runt sitt projicerade avtryck)
// i vyns yta? Konservativ: ett hörn bakom kameran ritar alltid.
bool boxVisible(const gfx::MapView& vy, double minX, double minY, double maxX,
                double maxY, float marginPx);
// Samma fråga för en låda i rymden med ritningens kamera: i 2D-vägen och
// för en plan låda (z = 0) EXAKT `boxVisible` ovan, annars lådans åtta hörn
// genom ritningens projektion (camera_math `Projection`).
bool boxVisible(const PaintContext& f, double minX, double minY, double minZ,
                double maxX, double maxY, double maxZ, float marginPx);

// Rutnätet: linjer var `size` världsenhet (glesare när de skulle hamna
// närmare än `minPx` logiska px), i färgen och bredden (logiska px, 0 =
// hårlinje). En statisk mesh per färg och fönster — en kameraändring laddar
// inte upp. HUVUDLINJERNA (`major` > 1): var `major`:e linje i det rutnät som
// ritas, i `majorColor`, ovanpå.
void drawGrid(const PaintContext& f, double size, gfx::Color color, float minPx,
              float widthPx, int major = 0, gfx::Color majorColor = {});
// Rutnätets meshar skapade nu, med samma villkor som `drawGrid` — 3D-målets
// förberedelse (inget får laddas upp inne i målet).
void prepareGrid(const PaintContext& f, double size, gfx::Color color,
                 float minPx, float widthPx, int major = 0,
                 gfx::Color majorColor = {});

// ---- LAGREN — delade i förberedelse och ritning

// Det förberedelsen lämnar åt ritningen — etiketternas `LabelFrame` och
// lagrens avgjorda placering. Definierad i labels.h (den bär `LabelFrame`,
// och labels.h ser redan den här headern); den som anropar funktionerna
// nedan inkluderar labels.h.
struct LayerFrame;

// De synliga märkta lagren byggs om nu — 3D-målet behöver scenens låda (och
// därmed vyns klipplan) före förberedelsen, som annars bygger om lager för
// lager.
void rebuildDirty(SceneData& scene);

// FÖRBEREDELSEN: de märkta lagren byggs om, varje Glyph-körning i ett synligt
// lager byggs för fönstret (RESIDENT — också utanför zoomintervallet), de
// RITADE körningarna samlas i ritordning och etiketterna placeras (labels.h).
// `residentFirst` (3D-målet): dessutom synkas varje chunk
// och hämtas varje bild och ramp de synliga lagren ritar — allt som laddar
// upp sker då HÄR, före målet. 2D-vägen synkar i ritningen.
// UPPLADDNINGEN I SYNLIGT-FÖRST-ORDNING: det som syns i vyn —
// föremålen och bilderna för en körning med en synlig chunk — går först,
// närmast ögat först, och resten sedan med det som blir kvar av framens
// budget (`prepareUploads`); det osynliga blir resident över de följande
// framesen. Chunkarna har ingen budget och synkas alla.
// `labelFade`: etiketterna tonar in och ut. ETIKETTERNA placeras för vyn
// (`f.view` — bara dess lager tar plats) i `f.labelSlot`; en DEL-VYS
// förberedelse rör bara vyns egna lager — resten har huvudvyns
// redan gjort resident.
LayerFrame prepareLayers(const PaintContext& f,
                         const std::shared_ptr<SceneData>& scene,
                         bool labelFade, bool residentFirst);

// UPPLADDNINGEN: föremålen och bildkörningarnas bilder i
// vyns synliga lager — de som syns i vyn (ritningens gallring) närmast ögat
// först, och sedan resten i lagrens ordning med det som blir kvar av framens
// uppladdningsbudget. 3D-målets förberedelse kör den (`prepareLayers`), och
// 2D-vägen efter sin ritning, där de synliga redan laddats upp. Det som är
// uppe kostar en uppslagning. Med `visible` lämnas de synliga föremålen där
// (labels.h `LayerFrame::visible`), så att ritningen ritar ur listan.
void prepareUploads(const PaintContext& f, const SceneData& scene,
                    LayerFrame* visible = nullptr);

// Vad `drawGround` ritar av Ground-lagren: GEOMETRIN (bilder, ytor, linjer —
// också i rymden — den liggande texten och föremålen) och/eller ETIKETTERNA
// (stående text och markörer). 2D-vägen ritar båda i ett svep — lagren och
// körningarna i ritordning. Med TERRÄNG (drape.h)
// ritar Geometry bara föremålen: resten ritas i draperingen, `Drape` —
// bilderna, ytorna, linjerna och den liggande texten, utan synlighet.
enum class GroundPart : std::uint8_t { Geometry = 1, Labels = 2, All = 3,
                                       Drape = 4 };

// MARKEN: Ground-lagren i ordning, utan djup (målarordning) — i 2D-vägen alla
// lager. Synlighet, zoomintervall och gallring som vanligt; ett lager utanför
// sitt zoomintervall hålls ändå resident. Med `paint` ritar GEOMETRIN också
// lagrens målare — aldrig etiketterna eller draperingen, som inte
// ritas om varje bildruta.
void drawGround(const PaintContext& f, const SceneData& scene,
                const LayerFrame& lf, GroundPart parts,
                const LayerPaint* paint = nullptr);

// WORLD-LAGREN i ordning, varje lager med sitt renderläge — etiketterna
// djuptestade men utan skrivning (style3d.h) — och Terrain-lagrens linjer och
// text (deras meshar ritar `drawTerrain`); med `paint` också lagrens målare
// med lagrets renderläge. Bara i 3D-målet.
void drawWorld(const PaintContext& f, const SceneData& scene,
               const LayerFrame& lf, const LayerPaint* paint = nullptr);

// TERRÄNGEN (target3d.h steg 2): Terrain-lagrens meshar
// och ytor i rymden med lagrets renderläge, var och en med sin drapering ur
// `lf.drapes` (scene3d.cpp binder den). Bara i 3D-målet.
void drawTerrain(const PaintContext& f, const SceneData& scene,
                 const LayerFrame& lf);

// Ritas lagret i ritningen — i vyn, inom sitt
// zoomintervall och inte helt genomskinligt? Ett lager som inte ritas hålls
// ändå resident. Synligheten (`LayerData::visible`) prövar anroparen.
bool layerDrawn(const PaintContext& f, const LayerData& layer);
// ZOOMINTERVALLET — lagrens (`setLayerZoomRange`) och etiketternas
// (`TextStyle::minZoom`/`maxZoom`) EN regel: 0 = obegränsat åt det hållet, och
// en okänd zoom (≤ 0, eller icke-ändlig) räknas som synlig.
bool zoomInRange(double minZoom, double maxZoom, double zoom);

// HELSKÄRMSPASSEN (target3d.h steg 1): de synliga och
// ritade lagrens pass i lagrens ordning, utan djup, med lagrets blandning och
// opacitet (scene3d.h `drawScreenPass`). Programmen och texturerna har
// förberedelsen redan hämtat. Bara i 3D-målet.
void drawPasses(const PaintContext& f, const SceneData& scene,
                const LayerFrame& lf);

} // namespace detail
} // namespace glaze
