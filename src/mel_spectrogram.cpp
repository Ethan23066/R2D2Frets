#include "mel_spectrogram.hpp"
#include "miniaudio.h"

#include <algorithm>
#include <cmath>
#include <complex>
#include <numbers>

namespace {

constexpr uint32_t FFT_SIZE = 1024;
constexpr uint32_t HOP_SIZE = 441;   // 10 ms à 44100 Hz
constexpr uint32_t N_MELS   = 64;
constexpr float    MIN_FREQ = 55.0f;
constexpr float    MAX_FREQ = 8000.0f;

void fft_radix2(std::vector<std::complex<float>>& a) {
    const size_t n = a.size();
    for (size_t i = 1, j = 0; i < n; ++i) {
        size_t bit = n >> 1;
        for (; j & bit; bit >>= 1) j ^= bit;
        j ^= bit;
        if (i < j) std::swap(a[i], a[j]);
    }

    for (size_t len = 2; len <= n; len <<= 1) {
        float ang = -2.0f * std::numbers::pi_v<float> / static_cast<float>(len);
        std::complex<float> wlen(std::cos(ang), std::sin(ang));
        for (size_t i = 0; i < n; i += len) {
            std::complex<float> w(1.0f, 0.0f);
            for (size_t j = 0; j < len / 2; ++j) {
                std::complex<float> u = a[i + j];
                std::complex<float> v = a[i + j + len / 2] * w;
                a[i + j] = u + v;
                a[i + j + len / 2] = u - v;
                w *= wlen;
            }
        }
    }
}

float hz_to_mel(float hz) { return 2595.0f * std::log10(1.0f + hz / 700.0f); }
float mel_to_hz(float mel) { return 700.0f * (std::pow(10.0f, mel / 2595.0f) - 1.0f); }

std::vector<std::vector<float>> build_mel_filterbank(uint32_t sample_rate) {
    constexpr size_t n_bins = FFT_SIZE / 2 + 1;
    std::vector<std::vector<float>> filters(N_MELS, std::vector<float>(n_bins, 0.0f));

    float mel_min = hz_to_mel(MIN_FREQ);
    float mel_max = hz_to_mel(MAX_FREQ);

    std::vector<size_t> bin_points(N_MELS + 2);
    for (size_t m = 0; m < N_MELS + 2; ++m) {
        float mel = mel_min + (mel_max - mel_min) * (static_cast<float>(m) / static_cast<float>(N_MELS + 1));
        float hz = mel_to_hz(mel);
        bin_points[m] = static_cast<size_t>(std::floor((FFT_SIZE + 1) * hz / static_cast<float>(sample_rate)));
        bin_points[m] = std::min(bin_points[m], n_bins - 1);
    }

    for (size_t m = 0; m < N_MELS; ++m) {
        size_t left = bin_points[m];
        size_t center = bin_points[m + 1];
        size_t right = bin_points[m + 2];

        for (size_t k = left; k < center; ++k) {
            if (center > left) filters[m][k] = static_cast<float>(k - left) / static_cast<float>(center - left);
        }
        for (size_t k = center; k <= right; ++k) {
            if (right > center) filters[m][k] = static_cast<float>(right - k) / static_cast<float>(right - center);
        }
    }
    return filters;
}

} // namespace

bool compute_log_mel_spectrogram(const std::filesystem::path& audio_path, MelSpectrogram& out_mel) {
    constexpr ma_uint32 sample_rate = 44100;
    ma_decoder_config cfg = ma_decoder_config_init(ma_format_f32, 1, sample_rate);
    ma_decoder decoder;

    if (ma_decoder_init_file(audio_path.string().c_str(), &cfg, &decoder) != MA_SUCCESS) {
        return false;
    }

    ma_uint64 total_frames = 0;
    ma_decoder_get_length_in_pcm_frames(&decoder, &total_frames);
    std::vector<float> pcm(total_frames);
    ma_uint64 frames_read = 0;
    ma_decoder_read_pcm_frames(&decoder, pcm.data(), total_frames, &frames_read);
    ma_decoder_uninit(&decoder);

    if (frames_read < FFT_SIZE) return false;
    pcm.resize(frames_read);

    std::vector<float> hann(FFT_SIZE);
    for (size_t i = 0; i < FFT_SIZE; ++i) {
        hann[i] = 0.5f * (1.0f - std::cos(2.0f * std::numbers::pi_v<float> * static_cast<float>(i) / static_cast<float>(FFT_SIZE - 1)));
    }

    auto mel_filters = build_mel_filterbank(sample_rate);
    const size_t n_bins = FFT_SIZE / 2 + 1;
    const size_t num_frames = (pcm.size() - FFT_SIZE) / HOP_SIZE + 1;

    out_mel.sample_rate = sample_rate;
    out_mel.hop_size = HOP_SIZE;
    out_mel.n_mels = N_MELS;
    out_mel.num_frames = static_cast<uint32_t>(num_frames);
    out_mel.data.resize(num_frames * N_MELS);

    std::vector<std::complex<float>> fft_buf(FFT_SIZE);
    std::vector<float> power_spec(n_bins);

    float min_val = 1e9f;
    float max_val = -1e9f;

    for (size_t f = 0; f < num_frames; ++f) {
        const size_t offset = f * HOP_SIZE;
        for (size_t i = 0; i < FFT_SIZE; ++i) {
            fft_buf[i] = std::complex<float>(pcm[offset + i] * hann[i], 0.0f);
        }

        fft_radix2(fft_buf);

        for (size_t k = 0; k < n_bins; ++k) {
            float re = fft_buf[k].real();
            float im = fft_buf[k].imag();
            power_spec[k] = (re * re + im * im) / static_cast<float>(FFT_SIZE);
        }

        for (size_t m = 0; m < N_MELS; ++m) {
            float mel_energy = 0.0f;
            for (size_t k = 0; k < n_bins; ++k) {
                mel_energy += power_spec[k] * mel_filters[m][k];
            }
            float log_val = std::log10(std::max(mel_energy, 1e-8f));
            out_mel.data[f * N_MELS + m] = log_val;
            min_val = std::min(min_val, log_val);
            max_val = std::max(max_val, log_val);
        }
    }

    float range = std::max(max_val - min_val, 1e-5f);
    for (float& v : out_mel.data) {
        v = (v - min_val) / range;
    }

    return true;
}

bool generate_spectral_chart(
    const std::filesystem::path& audio_path,
    Chart& out_chart,
    float sensitivity,
    uint32_t min_interval_ms
) {
    MelSpectrogram mel;
    if (!compute_log_mel_spectrogram(audio_path, mel) || mel.num_frames < 50) {
        return false;
    }

    std::vector<float> flux(mel.num_frames, 0.0f);
    for (uint32_t f = 1; f < mel.num_frames; ++f) {
        float pos_diff_sum = 0.0f;
        for (uint32_t m = 0; m < mel.n_mels; ++m) {
            float diff = mel.data[f * mel.n_mels + m] - mel.data[(f - 1) * mel.n_mels + m];
            if (diff > 0.0f) pos_diff_sum += diff;
        }
        flux[f] = pos_diff_sum;
    }

    out_chart = Chart{};
    out_chart.title = audio_path.stem().string();
    out_chart.audio_path = audio_path;
    out_chart.bpm = 120.0f;

    constexpr uint32_t half_win = 15; // +/- 150 ms
    uint32_t last_note_ms = 0;
    uint8_t current_lane = 2;
    uint32_t prev_best_band = 32;

    for (uint32_t f = half_win; f + half_win < mel.num_frames; ++f) {
        float local_sum = 0.0f;
        for (uint32_t j = f - half_win; j <= f + half_win; ++j) {
            local_sum += flux[j];
        }
        float local_avg = local_sum / static_cast<float>(2 * half_win + 1);

        bool is_peak = flux[f] > flux[f - 1] && flux[f] >= flux[f + 1];
        if (is_peak && flux[f] > local_avg * sensitivity && flux[f] > 0.25f) {
            uint32_t time_ms = f * 10;
            if (time_ms - last_note_ms < min_interval_ms) continue;

            uint32_t best_band = 0;
            float max_jump = 0.0f;
            for (uint32_t m = 0; m < mel.n_mels; ++m) {
                float jump = mel.data[f * mel.n_mels + m] - mel.data[(f - 1) * mel.n_mels + m];
                if (jump > max_jump) {
                    max_jump = jump;
                    best_band = m;
                }
            }

            int band_diff = static_cast<int>(best_band) - static_cast<int>(prev_best_band);
            if (band_diff > 4 && current_lane < 4) current_lane++;
            else if (band_diff < -4 && current_lane > 0) current_lane--;
            else if (time_ms - last_note_ms < 260) {
                current_lane = (current_lane == 4) ? 3 : (current_lane == 0 ? 1 : current_lane + ((f % 2 == 0) ? 1 : -1));
            }

            float start_energy = mel.data[f * mel.n_mels + best_band];
            uint32_t end_f = f + 1;
            while (end_f < mel.num_frames && (end_f - f) < 120) {
                if (mel.data[end_f * mel.n_mels + best_band] < start_energy * 0.85f) break;
                end_f++;
            }
            uint32_t duration_ms = (end_f - f) * 10;
            if (duration_ms < 240) duration_ms = 0;

            for (auto it = out_chart.notes.rbegin(); it != out_chart.notes.rend(); ++it) {
                if (it->lane == current_lane && it->duration_ms > 0) {
                    if (it->time_ms + it->duration_ms + 60 > time_ms) {
                        it->duration_ms = (time_ms > it->time_ms + 120) ? (time_ms - it->time_ms - 60) : 0;
                    }
                    break;
                }
            }

            out_chart.notes.push_back(Note{
                .time_ms = time_ms,
                .lane = current_lane,
                .duration_ms = duration_ms
            });

            last_note_ms = time_ms;
            prev_best_band = best_band;
        }
    }

    return true;
}
