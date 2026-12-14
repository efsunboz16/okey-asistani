# Çekirdek C++ kaynak listesi. engine/CMakeLists.txt ve
# app/android/app/src/main/jni/CMakeLists.txt tarafından ortak kullanılır.
set(OKEY_ENGINE_DIR ${CMAKE_CURRENT_LIST_DIR})
set(OKEY_CORE_SOURCES
  ${OKEY_ENGINE_DIR}/src/bots.cpp
  ${OKEY_ENGINE_DIR}/src/decision.cpp
  ${OKEY_ENGINE_DIR}/src/game.cpp
  ${OKEY_ENGINE_DIR}/src/hand.cpp
  ${OKEY_ENGINE_DIR}/src/hand_solver.cpp
  ${OKEY_ENGINE_DIR}/src/rng.cpp
  ${OKEY_ENGINE_DIR}/src/search.cpp
  ${OKEY_ENGINE_DIR}/src/table.cpp
  ${OKEY_ENGINE_DIR}/src/engine_spec.cpp
  ${OKEY_ENGINE_DIR}/src/tile.cpp
  ${OKEY_ENGINE_DIR}/src/opponent_features.cpp
  ${OKEY_ENGINE_DIR}/src/opponent_model.cpp
  ${OKEY_ENGINE_DIR}/src/opponent_net.cpp
  ${OKEY_ENGINE_DIR}/src/opponent_net_weights.cpp
  ${OKEY_ENGINE_DIR}/src/tracker.cpp
  ${OKEY_ENGINE_DIR}/src/win.cpp
  ${OKEY_ENGINE_DIR}/src/version.cpp
)
set(OKEY_CORE_INCLUDE_DIR ${OKEY_ENGINE_DIR}/include)
