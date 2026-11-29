/* SPDX-License-Identifier: MPL-2.0 */
#pragma once
/* T0X1C - the generators and pattern tools (GEN page): Euclid, random melodies and drums, mutate, shift, reverse,
 * double, half. Each works on the track's playing pattern; lane -1 means every lane (DRUM) or the melody lane. */
#include "Model.h"
#include <string>
#include <vector>

namespace tx
{
namespace gen
{
std::vector<bool> euclid(int hits, int steps, int rotate);
void euclidFill(Project &p, int track, int lane, int hits, int steps, int rotate);
void randomMelody(Project &p, int track, int density, int range, uint32_t seed);
void randomDrums(Project &p, int track, int style, uint32_t seed);   /* style: 0 techno, 1 house, 2 breaks, 3 sparse */
void mutate(Project &p, int track, int amount, uint32_t seed);
void shift(Project &p, int track, int lane, int by);
void reverse(Project &p, int track, int lane);
void doubleLength(Project &p, int track);
void halfLength(Project &p, int track);
void clear(Project &p, int track, int lane);
void chordProgression(Project &p, int track, int which, uint32_t seed);   /* a progression of the scale on bars */
void setKey(Project &p, int root, int scale);   /* the key changes; the grids keep showing the same notes */
const char *drumStyleName(int s);
const char *progressionName(int s);
constexpr int kDrumStyles = 4;
constexpr int kProgressions = 6;
} // namespace gen

/* the factory projects */
int factoryCount();
const char *factoryName(int i);
void factoryProject(int i, Project &p);

/* a project as text (the .t0x1c files, the plugin's state) */
std::string toText(const Project &p);
bool fromText(const std::string &s, Project &p);
} // namespace tx
