#ifndef WTP_HARNESS_WAV_WRITER_H_
#define WTP_HARNESS_WAV_WRITER_H_

#include <string>
#include <vector>

// Writes a stereo 24-bit PCM WAV file. Samples are -1..+1 and are clamped.
bool WriteWav24(const std::string& path, const std::vector<float>& left,
                const std::vector<float>& right, int sample_rate);

#endif  // WTP_HARNESS_WAV_WRITER_H_
