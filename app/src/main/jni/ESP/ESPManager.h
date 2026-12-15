#include <mutex>
#include <time.h>

void *myPlayer = NULL;

// Монотонное время в миллисекундах (для определения "протухших" объектов)
static long long espNowMs() {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (long long) ts.tv_sec * 1000LL + ts.tv_nsec / 1000000LL;
}

struct enemy_t {
    void *object;
    Vector3 location;
    int health;
    long long lastSeen; // когда у объекта в последний раз вызывался Update()
};

// FIX: список врагов меняется из игрового потока (хук Update) и читается из UI-потока
// (ESPView.onDraw -> DrawOn). Раньше доступ был без синхронизации -> гонка и краши.
// Теперь все операции идут под мьютексом.
class ESPManager {
public:
    std::vector<enemy_t *> *enemies;
    std::mutex lock;

    // Если у объекта дольше этого времени не вызывался Update() - он, скорее всего,
    // уничтожен/выключен. К такому указателю больше нельзя обращаться (иначе краш).
    static constexpr long long STALE_MS = 1500;

    ESPManager() {
        enemies = new std::vector<enemy_t *>();
    }

    // Вызывать только под lock
    enemy_t *findLocked(void *enemyObject) {
        for (size_t i = 0; i < enemies->size(); i++) {
            if ((*enemies)[i]->object == enemyObject) {
                return (*enemies)[i];
            }
        }
        return NULL;
    }

    bool isEnemyPresent(void *enemyObject) {
        std::lock_guard<std::mutex> guard(lock);
        return findLocked(enemyObject) != NULL;
    }

    void removeEnemy(enemy_t *enemy) {
        std::lock_guard<std::mutex> guard(lock);
        for (size_t i = 0; i < enemies->size(); i++) {
            if ((*enemies)[i] == enemy) {
                delete (*enemies)[i]; // FIX: утечка памяти (enemy_t никогда не удалялся)
                enemies->erase(enemies->begin() + i);
                return;
            }
        }
    }

    void tryAddEnemy(void *enemyObject) {
        if (enemyObject == NULL) return; // FIX: раньше в список мог попасть NULL

        long long now = espNowMs();
        {
            std::lock_guard<std::mutex> guard(lock);
            enemy_t *existing = findLocked(enemyObject);
            if (existing != NULL) {
                existing->lastSeen = now; // объект жив - Update() только что вызвался
                return;
            }
        }

        // il2cpp-функцию вызываем вне мьютекса
        if (IsPlayerDead(enemyObject)) {
            return;
        }

        std::lock_guard<std::mutex> guard(lock);
        if (findLocked(enemyObject) != NULL) return;

        enemy_t *newEnemy = new enemy_t();
        newEnemy->object = enemyObject;
        newEnemy->health = 0;
        newEnemy->lastSeen = now;
        enemies->push_back(newEnemy);
    }

    // Безопасная копия списка для отрисовки. Заодно выкидывает протухшие объекты,
    // чтобы не дёргать il2cpp-методы на уже уничтоженных GameObject (краш "OnDestroy").
    std::vector<void *> snapshot() {
        std::vector<void *> result;
        long long now = espNowMs();
        std::lock_guard<std::mutex> guard(lock);
        for (size_t i = 0; i < enemies->size();) {
            enemy_t *current = (*enemies)[i];
            if (now - current->lastSeen > STALE_MS) {
                delete current;
                enemies->erase(enemies->begin() + i);
                continue; // FIX: не увеличиваем i после erase (раньше элементы пропускались)
            }
            result.push_back(current->object);
            i++;
        }
        return result;
    }

    void updateEnemies(void *enemyObject) {
        std::vector<void *> objects = snapshot();
        for (size_t i = 0; i < objects.size(); i++) {
            if (IsPlayerDead(objects[i])) {
                removeEnemyGivenObject(objects[i]);
            }
        }
    }

    void removeEnemyGivenObject(void *enemyObject) {
        std::lock_guard<std::mutex> guard(lock);
        for (size_t i = 0; i < enemies->size(); i++) {
            if ((*enemies)[i]->object == enemyObject) {
                delete (*enemies)[i];
                enemies->erase(enemies->begin() + i);
                return;
            }
        }
    }

};

