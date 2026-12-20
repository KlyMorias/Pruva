#pragma once
#include "pci.h"
bool hda_init(Pci *dev,i16 *samples,int periods,int frames);
bool hda_start(void);
int hda_position(void);
void hda_stop(void);
const char *hda_input_name(void);
bool hda_record(i16 *data,int periods,int frames);
int hda_record_position(void);
bool hda_record_stop(void);
