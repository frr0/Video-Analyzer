#include <iostream>
#include <string>
#include <vector>

// Questo blocco deve racchiudere TUTTI gli header di FFmpeg
extern "C" {
#include <libavformat/avformat.h>
#include <libavcodec/avcodec.h>
#include <libavutil/pixdesc.h>
#include <libavutil/avutil.h>
}
// Funzione helper per mappare il tipo di frame a una stringa leggibile
char get_frame_type_char(enum AVPictureType type) {
    switch (type) {
        case AV_PICTURE_TYPE_I: return 'I';
        case AV_PICTURE_TYPE_P: return 'P';
        case AV_PICTURE_TYPE_B: return 'B';
        default: return '?';
    }
}

int main(int argc, char* argv[]) {
    if (argc < 2) {
        std::cerr << "Uso: " << argv[0] << " <file_video>" << std::endl;
        return 1;
    }

    const char* filename = argv[1];
    AVFormatContext* format_ctx = nullptr;

    // 1. Apri il container e leggi l'header
    if (avformat_open_input(&format_ctx, filename, nullptr, nullptr) < 0) {
        std::cerr << "Errore: Impossibile aprire il file " << filename << std::endl;
        return 1;
    }

    // 2. Recupera le informazioni sui flussi
    if (avformat_find_stream_info(format_ctx, nullptr) < 0) {
        std::cerr << "Errore: Impossibile trovare le info sui flussi" << std::endl;
        avformat_close_input(&format_ctx);
        return 1;
    }

    // Trova il flusso video principale
    int video_stream_idx = -1;
    AVCodecParameters* codec_params = nullptr;
    AVStream* video_stream = nullptr;

    for (unsigned int i = 0; i < format_ctx->nb_streams; i++) {
        if (format_ctx->streams[i]->codecpar->codec_type == AVMEDIA_TYPE_VIDEO) {
            video_stream_idx = i;
            codec_params = format_ctx->streams[i]->codecpar;
            video_stream = format_ctx->streams[i];
            break;
        }
    }

    if (video_stream_idx == -1) {
        std::cerr << "Errore: Nessun flusso video trovato nel file" << std::endl;
        avformat_close_input(&format_ctx);
        return 1;
    }

    // --- REPORT GENERALE METADATI ---
    std::cout << "========================================\n";
    std::cout << "         VIDEO ANALYZER REPORT          \n";
    std::cout << "========================================\n";
    
    // Codec e Profilo
    const AVCodec* codec = avcodec_find_decoder(codec_params->codec_id);
    std::cout << "Codec Video:  " << (codec ? codec->name : "Sconosciuto") << "\n";
    std::cout << "Risoluzione:  " << codec_params->width << "x" << codec_params->height << "\n";
    
    // Pixel Format (YUV, RGB, sottocampionamento)
    const char* pix_fmt_name = av_get_pix_fmt_name(static_cast<AVPixelFormat>(codec_params->format));
    std::cout << "Pixel Format: " << (pix_fmt_name ? pix_fmt_name : "Sconosciuto") << "\n";

    // Bitrate complessivo del file (espresso in bps, convertito in kbps)
    std::cout << "Bitrate File: " << format_ctx->bit_rate / 1000 << " kbps\n";

    // Frame Rate (calcolato come frazione)
    if (video_stream->avg_frame_rate.den > 0) {
        double fps = av_q2d(video_stream->avg_frame_rate);
        std::cout << "Frame Rate:   " << fps << " fps\n";
    }

    // --- ANALISI GOP STRUTTURA (Richiede inizializzazione del decoder) ---
    AVCodecContext* codec_ctx = avcodec_alloc_context3(codec);
    avcodec_parameters_to_context(codec_ctx, codec_params);
    avcodec_open2(codec_ctx, codec, nullptr);

    AVPacket* packet = av_packet_alloc();
    AVFrame* frame = av_frame_alloc();

    std::vector<char> gop_structure;
    int frame_count = 0;
    const int max_frames_to_analyze = 30; // Ci limitiamo ai primi 30 frame per vedere il pattern del GOP

    std::cout << "\nAnalisi Struttura GOP (Primi " << max_frames_to_analyze << " frame):\n[";

    while (av_read_frame(format_ctx, packet) == 0 && frame_count < max_frames_to_analyze) {
        if (packet->stream_index == video_stream_idx) {
            // Invia il pacchetto al decoder
            if (avcodec_send_packet(codec_ctx, packet) == 0) {
                // Ricevi il frame decodificato (un pacchetto può generare zero o più frame a causa del riordinamento B-frame)
                while (avcodec_receive_frame(codec_ctx, frame) == 0) {
                    char type = get_frame_type_char(frame->pict_type);
                    std::cout << type << " ";
                    frame_count++;
                }
            }
        }
        av_packet_unref(packet);
    }
    std::cout << "...]\n";
    std::cout << "========================================\n";

    // Pulizia finale
    av_frame_free(&frame);
    av_packet_free(&packet);
    avcodec_free_context(&codec_ctx);
    avformat_close_input(&format_ctx);

    return 0;
}
