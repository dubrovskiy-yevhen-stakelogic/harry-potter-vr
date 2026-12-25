// Desk bench developer options (HPVR_DEVELOPER_MAPS && HPVR_PCVR only; included inside that guard).
// `health <n>`: Harry's health (1..100), so the retail random-frog law (SetupRandomBeans: no frog at full health)
// can be exercised. `frogroll force|retail`: the next container rolls come up as the frog (BenchFrogDice).
void QuestScene::BenchHealth(unsigned health){
    auto& p=state_->frontend.progress;p.health=std::clamp(health,1U,100U);
    HPVR_LOGI("[hpvr.bench.health] status=DONE health=%u",p.health);
}
void QuestScene::BenchFrogRoll(bool force){
    g_bench_force_frog_roll=force;
    HPVR_LOGI("[hpvr.bench.frogroll] status=DONE mode=%s",force?"force":"retail");
}
