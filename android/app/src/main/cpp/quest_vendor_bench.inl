// Bench-only `beans <n>` / `beans =<n>` (PCVR developer builds, like quest_bench_probes.inl): adds n
// Bertie Bott's beans (a negative n spends them), or sets the HUD count to exactly n, so a vendor sale (fred.Bump:
// numBeans >= salePrice) can be proved on a map started from the bench without walking every chest first.
// Logs the HUD bean count (QuestFrontEnd::ReportValue(0)) before and after.
void QuestScene::BenchBeans(int count,bool set){
    auto& s=*state_;auto& p=s.frontend.progress;
    const unsigned before=s.frontend.ReportValue(0);
    long long delta=set?static_cast<long long>(count)-before:count;
    if(set&&before==0&&p.spent_beans>0){  // a spent surplus hides below zero: clear it first so the count is exact
        const unsigned surplus=p.spent_beans;p.spent_beans=0;
        const unsigned free=s.frontend.ReportValue(0);p.spent_beans=std::min(surplus,free);
        delta=static_cast<long long>(count)-static_cast<long long>(s.frontend.ReportValue(0));
    }
    if(delta>0){
        const auto give=static_cast<unsigned>(std::min<long long>(delta,1000000));
        const unsigned refund=std::min(p.spent_beans,give);p.spent_beans-=refund;
        p.banked_beans=std::min(1000000U,p.banked_beans+(give-refund));
    }else if(delta<0)p.spent_beans=static_cast<unsigned>(std::min<long long>(p.spent_beans-delta,1000000));
    s.bean_hud_time=4;
    HPVR_LOGI("[hpvr.bench.beans] op=%s n=%d before=%u after=%u map=%u",set?"SET":"ADD",count,before,s.frontend.ReportValue(0),s.map_id);
}
