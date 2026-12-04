// PreToolUse: chặn `idf.py monitor` vì lệnh này không tự thoát và làm treo agent.
// Chỉ khớp khi idf.py là lệnh được chạy, không khớp khi chỉ nhắc tới nó (grep, commit message).
const MONITOR = /(?:^|[;&|\n({])\s*(?:rtk\s+(?:proxy\s+)?)?(?:\S*python\S*\s+)?(?:\S*[\\/])?idf\.py\s(?:[^;|&\n]*\s)?monitor\b/;

let input = '';
process.stdin.on('data', (chunk) => (input += chunk));
process.stdin.on('end', () => {
  const command = JSON.parse(input).tool_input?.command ?? '';
  if (!MONITOR.test(command)) return;
  console.log(JSON.stringify({
    hookSpecificOutput: {
      hookEventName: 'PreToolUse',
      permissionDecision: 'deny',
      permissionDecisionReason:
        'idf.py monitor không tự thoát. Dùng tools/readlog.py COM3 9, hoặc tools/run.ps1 <app> để build, nạp và đọc log.',
    },
  }));
});
