// Use only for CheckFestivalPhones -CheckLocalName. The real relay application
// is run against its in-memory rehearsal database with an isolated test roster.
import assert from 'node:assert/strict';
import {createServer} from 'node:http';
import {database} from '../RegistrationRelay/local.mjs';
import worker from '../RegistrationRelay/dist/server/index.js';

const db=database(), origin='http://127.0.0.1:8718';
let privateSeatChecked=false;
const server=createServer(async(req,res)=>{
  try{
    const parts=[];for await(const part of req)parts.push(part);
    const body=Buffer.concat(parts);
    if(req.url.endsWith('/sync')){
      const data=JSON.parse(body);
      assert.deepEqual(Object.keys(data).sort(),['owners','results','state']);
      assert(!body.includes('LOCAL_ONLY_NAME') && !body.includes('706892'));
      if(data.state.horses[0].status==='ready'){
        assert.equal(data.state.horses[0].name,'');
        assert.equal(data.owners[0],'');
        privateSeatChecked=true;
      }
    }
    const result=await worker.fetch(new Request(origin+req.url,{method:req.method,headers:req.headers,...(parts.length?{body}:{})}),{DB:db});
    res.writeHead(result.status,Object.fromEntries(result.headers));res.end(Buffer.from(await result.arrayBuffer()));
    if(req.url.endsWith('/close')){
      assert(privateSeatChecked,'Did not receive the redacted operator-PC seat');
      console.log('PASS private test name and operator credential absent from sync; occupied slot preserved.');
      server.close();
    }
  }catch(error){res.writeHead(500);res.end();console.error(error);process.exitCode=1;server.close();}
});
server.listen(8718,'127.0.0.1',()=>console.log('Local registration data check is listening.'));
