package main
import ("bufio";"crypto/sha256";"encoding/json";"fmt";"os";"os/exec";"strconv";"strings")
var chart []byte
func must(e error){if e!=nil{panic(e)}}
func readChart(){var e error;chart,e=os.ReadFile("fixture.json");must(e)}
type Record struct{ Id int `json:"id"`;Score int `json:"score"`;Active bool `json:"active"`;Label string `json:"label"` }
func task(line string)string{
  f:=strings.Fields(line)
  switch f[0] {
  case "noop":return "ok"
  case "cpu":n,e:=strconv.Atoi(f[1]);must(e);x:=uint32(1);for i:=0;i<n;i++{x=1664525*x+1013904223};return strconv.FormatUint(uint64(x),10)
  case "json":var rows []Record;must(json.Unmarshal(chart,&rows));sum:=0;for _,r:=range rows{if r.Active{sum+=r.Score+r.Id}};return strconv.Itoa(sum)
  case "file":b,e:=os.ReadFile("fixture.bin");must(e);return fmt.Sprintf("%x",sha256.Sum256(b))
  case "spawn":b,e:=exec.Command("/usr/bin/printf","bridge_ok").Output();must(e);return string(b)
  }
  panic("unknown request")
}
func main(){if os.Args[1]=="serve"{readChart();fmt.Println("ready");s:=bufio.NewScanner(os.Stdin);for s.Scan(){if s.Text()=="quit"{break};fmt.Println(task(s.Text()))};must(s.Err())}else{if os.Args[1]=="json"{readChart()};fmt.Println(task(strings.Join(os.Args[1:]," ")))}}
