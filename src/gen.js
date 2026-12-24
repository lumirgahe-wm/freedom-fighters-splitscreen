// Derives ffcoop.c from the reviewed ffprobe.c: same protections, plus main-thread commands.
const fs=require('fs');let s=fs.readFileSync(process.argv[2],'utf8').replace(/\r\n/g,'\n');
const rep=(a,b)=>{if(s.split(a).length!==2)throw Error('anchor: '+a.slice(0,50));s=s.replace(a,()=>b)};
rep('// No game memory is written except the one IAT slot in step 5.','// ffcoop: ALSO writes game state, only on a command in ffcmd.txt, on the main thread (PeekMessageA hook).');
rep('// ---- read-only probe ---',fs.readFileSync(process.argv[3],'utf8').replace('//RULES',()=>fs.readFileSync(__dirname+'/rules_part.c','utf8')).replace('//OPTIONS',()=>fs.readFileSync(__dirname+'/options_part.c','utf8').replace('//START',()=>fs.readFileSync(__dirname+'/start_part.c','utf8'))+'\n'+fs.readFileSync(__dirname+'/movie_part.c','utf8')).replace('//DIAG',()=>fs.readFileSync(__dirname+'/diag_part.c','utf8')).replace('//INPUT',()=>fs.readFileSync(__dirname+'/input_part.c','utf8').replace('//ASSIGN',()=>fs.readFileSync(__dirname+'/assign_part.c','utf8')))+'\n// ---- read-only probe ---');
// pointer found at *(*(engine+0x9b)+8): no .data scan needed
const a=s.indexOf('static DWORD find_geombuffer'),b=s.indexOf('static DWORD WINAPI probe_thread');s=s.slice(0,a)+s.slice(b);
const c=s.indexOf('            if (sig != lastsig) {'),d=s.indexOf('            lastsig = sig;');s=s.slice(0,c)+s.slice(d);
rep('    logf("save redirection active");','    logf("save redirection active");\n    g_mainthread = GetCurrentThreadId();\n    swprintf_s(g_cmdpath, MAX_PATH, L"%s\\\\ffcmd.txt", dir);\n    AddVectoredExceptionHandler(1, veh);\n    if (!patch_peek()) { die("PeekMessageA hook failed"); return FALSE; }\n    patch_input(); patch_early();');
fs.writeFileSync(process.argv[4],s);
