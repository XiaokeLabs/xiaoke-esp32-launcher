#pragma once
#include <algorithm>
#include <array>
#include <cstdint>
// 32 kHz PDM capture -> 16 kHz wire PCM. Bounded FIR suppresses aliases;
// state and phase survive DMA chunk boundaries and reset for each recording.
class VoiceDecimate2 {
 std::array<int16_t,32> history_{}; unsigned at_=0,phase_=0;
public:
 void Reset(){history_.fill(0);at_=phase_=0;}
 bool Push(int16_t input,int16_t &output){
  static constexpr int16_t taps[32]={34,57,-26,-135,-20,281,196,-445,-604,495,1345,-186,-2631,-1138,5989,13172,13172,5989,-1138,-2631,-186,1345,495,-604,-445,196,281,-20,-135,-26,57,34};
  history_[at_]=input;at_=(at_+1)%32;
  if((phase_^=1)!=0)return false;
  int64_t sum=0;
  for(unsigned i=0;i<32;++i)sum+=int32_t(history_[(at_+i)%32])*taps[i];
  output=static_cast<int16_t>(std::clamp<int64_t>((sum+16384)>>15,-32768,32767));return true;
 }
};
