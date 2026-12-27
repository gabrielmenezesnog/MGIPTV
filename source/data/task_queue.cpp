#include "data/task_queue.hpp"

#include <atomic>
#include <deque>
#include <exception>
#include <mutex>

#include <borealis.hpp>

namespace iptv {

namespace {

// Só os pedidos mais recentes interessam: o resto já rolou para fora da tela.
constexpr size_t kMaxPendingImages = 40;

std::atomic<int> pendingData{0};
std::mutex imageMutex;
std::deque<std::function<void(bool)>> images;
bool pumping = false;

template <typename Task>
void guarded(const Task& task) {
    try {
        task();
    } catch (const std::exception& e) {
        brls::Logger::error("Tarefa em segundo plano falhou: {}", e.what());
    } catch (...) {
        brls::Logger::error("Tarefa em segundo plano falhou");
    }
}

// Baixa uma imagem por vez (a mais recente primeiro) e cede a vez assim que
// houver dados esperando na fila.
void pumpImages() {
    while (pendingData == 0) {
        std::function<void(bool)> task;
        {
            std::lock_guard<std::mutex> lock(imageMutex);
            if (images.empty()) {
                pumping = false;
                return;
            }
            task = std::move(images.back());
            images.pop_back();
        }
        guarded([&task] { task(false); });
    }
    brls::async(pumpImages);
}

}  // namespace

void runData(std::function<void()> task) {
    pendingData++;
    brls::async([task]() {
        guarded(task);
        pendingData--;
    });
}

void runImage(std::function<void(bool)> task) {
    std::function<void(bool)> dropped;
    bool start = false;
    {
        std::lock_guard<std::mutex> lock(imageMutex);
        images.push_back(std::move(task));
        if (images.size() > kMaxPendingImages) {
            dropped = std::move(images.front());
            images.pop_front();
        }
        if (!pumping) {
            pumping = true;
            start = true;
        }
    }
    if (dropped) guarded([&dropped] { dropped(true); });
    if (start) brls::async(pumpImages);
}

}  // namespace iptv
