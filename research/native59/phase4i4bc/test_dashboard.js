/* SPDX-License-Identifier: Apache-2.0
 * Exercise the exact inline filter and summary code in a minimal DOM. */
'use strict';
const fs = require('node:fs'), vm = require('node:vm'), assert = require('node:assert/strict');
const html=fs.readFileSync(__dirname+'/evidence/index.html','utf8');
const els={};
for(const [,key] of html.matchAll(/id="(\w+)"/g)) els[key]={value:''};
els.payload.textContent=html.split('id="payload">')[1].split('</script>')[0];
const document={
    getElementById:id=>els[id],
    querySelectorAll:()=>Object.values(els),
};
function select(panel,control,level,team,subset='',find=''){
    for(const [k,v] of Object.entries({panel,control,level,team,subset,find}))els[k].value=String(v);
}
select('dev','M',9,1);
const test=vm.runInNewContext(html.split('<script>')[1].split('</script>')[0]+'\nupdate;', {document});
assert.equal(test(),39);
assert(els.metrics.innerHTML.includes('80,021'));
select('dev','R',8,4,'Routed');
assert.equal(test(),1);
assert.match(els.rows.innerHTML,/cadence/);
select('dev','R0',10,10,'Probe failure');
assert.equal(test(),1);
select('dev','R0',9,2);
assert.equal(test(),0);
assert.match(els.note.textContent,/No recorded/);
select('aux','R',8,1,'New inversions');
assert.equal(test(),2);
assert.equal(els.control.value,'M');
select('aux','M','',1,'Growth');
assert.equal(test(),12);
select('aux','M','',1,'Growth','spike8x128');
assert.equal(test(),3);
select('aux','M',1,10,'','s3');
assert.equal(test(),1);
assert.match(els.rows.innerHTML,/1,186,433/);
console.log('Dashboard filter and edge cases passed.');
