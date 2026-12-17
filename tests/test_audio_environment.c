#include "presentation/audio.h"

#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <string.h>

static void TestPresentationMapping(void)
{
    EnvironmentPresentationState presentation = {
        .audioRain = 0.72f,
        .audioWind = 0.45f,
        .audioForest = 0.33f,
        .audioWater = 0.64f,
        .audioCave = 0.22f,
        .audioNether = 0.81f,
        .audioShip = 0.58f,
        .audioTornado = 0.76f,
        .audioFire = 0.67f,
        .lightningFlash = 0.91f
    };
    AudioEnvironmentState audio = AudioEnvironmentFromPresentation(&presentation);
    assert(audio.rain == presentation.audioRain);
    assert(audio.wind == presentation.audioWind);
    assert(audio.forest == presentation.audioForest);
    assert(audio.water == presentation.audioWater);
    assert(audio.cave == presentation.audioCave);
    assert(audio.nether == presentation.audioNether);
    assert(audio.ship == presentation.audioShip);
    assert(audio.tornado == presentation.audioTornado);
    assert(audio.fire == presentation.audioFire);
    assert(audio.lightning == presentation.lightningFlash);

    presentation.audioRain = NAN;
    presentation.audioWind = 8.0f;
    presentation.audioFire = 9.0f;
    audio = AudioEnvironmentFromPresentation(&presentation);
    assert(audio.rain == 0.0f);
    assert(audio.wind == 1.0f);
    assert(audio.fire == 1.0f);
    audio = AudioEnvironmentFromPresentation(NULL);
    assert(audio.rain == 0.0f && audio.ship == 0.0f && audio.fire == 0.0f);
}

static void TestVolumeCategoriesWithoutDevice(void)
{
    AudioSetVolumes(0.8f, 0.6f, 0.3f);
    assert(fabsf(AudioMasterVolume() - 0.8f) < 0.0001f);
    assert(fabsf(AudioAmbientVolume() - 0.6f) < 0.0001f);
    assert(fabsf(AudioMusicVolume() - 0.3f) < 0.0001f);
    AudioSetVolumes(NAN, -1.0f, 2.0f);
    assert(AudioMasterVolume() == 0.0f);
    assert(AudioAmbientVolume() == 0.0f);
    assert(AudioMusicVolume() == 1.0f);
}

static void TestMaterialFractureWithoutDevice(void)
{
    enum { RATE = 44100, LENGTH = RATE / 5 };
    short samples[LENGTH], repeat[LENGTH];
    double tails[BLOCK_ACOUSTIC_COUNT] = {0};
    for (int kind = 0; kind <= BLOCK_ACOUSTIC_COUNT; ++kind) {
        AudioSynthesizeFracture((BlockAcoustic)kind, samples, LENGTH, RATE);
        AudioSynthesizeFracture((BlockAcoustic)kind, repeat, LENGTH, RATE);
        assert(memcmp(samples, repeat, sizeof(samples)) == 0);
        double start = 0, end = 0;
        for (int i = 0; i < LENGTH; ++i) {
            assert(samples[i] > -32000 && samples[i] < 32000);
            double energy = (double)samples[i] * samples[i];
            if (i < LENGTH/2) start += energy;
            else end += energy;
        }
        if (kind == BLOCK_ACOUSTIC_SILENT || kind == BLOCK_ACOUSTIC_COUNT) {
            assert(start + end == 0);
        } else {
            assert(start > end && end > 0);
            tails[kind] = end / start;
        }
    }
    assert(tails[BLOCK_ACOUSTIC_METAL] > tails[BLOCK_ACOUSTIC_ROCK]);
    assert(tails[BLOCK_ACOUSTIC_GLASS] > tails[BLOCK_ACOUSTIC_WOOD]);
}

int main(void)
{
    TestMaterialFractureWithoutDevice();
    TestPresentationMapping();
    TestVolumeCategoriesWithoutDevice();
    puts("audio environment tests passed");
    return 0;
}
