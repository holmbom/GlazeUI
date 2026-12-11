#pragma once
#include <glaze/glaze.h>

// FIXTUR för FÖNSTRETS EGET UTSEENDE — kompileras av targetet
// `calls_fixture` (en grön round-trip bevisar bara att reader och writer är
// överens — `.glazeui` BYGGS) och läses av roundtrip_gate (byte-identiteten)
// och preview_gate (`buildWindowTree` utför den, designraden sätter appen).
//
// Vad fixturen täcker:
//   designraden   APPENS utseende på ritbordet (Slate, en kommentar)
//   setWindow*    fönstrets egna fyra nakna anrop: ritningen, ett tema och
//                 en stil med UI + NAMN, och läget
//   knapp         en widget som ritas i fönstrets utseende
class AppearanceFixture : public glaze::AppWindow {
#pragma region GlazeBuilder
    // GENERERAD av GlazeBuilder — redigera i GlazeBuilder, inte för hand.
public:
    AppearanceFixture();

private:
    glaze::Button knapp;
    void initializeComponent();
#pragma endregion
};
