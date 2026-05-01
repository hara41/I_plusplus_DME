設計上の判断が必要な項目
以下の項目は仕様書の解釈またはハードウェア依存のため、実装者の決定が必要です。

1. ツールデータベース
現在 RefTool, NoTool, Tool1 のみ存在。実際のツール（A/B/C 角度、半径、ID、校正データ等）を何種類用意するか決める必要があります。

2. AlignTool のモデル
連続 A/B 軸か、インデックス化 A/B/C か。到達可能な姿勢（reachable orientations）の定義が必要です。

3. ToolCollection 階層
EnumToolCollection / EnumAllToolCollections で返すディレクトリ構造を決める必要があります（現在は "." のみ）。

4. GetErrorInfo の返却形式
現在は数値コードのみ。仕様上は引用符付き文字列 ("text") のデータ応答にするべきかどうか。

5. EnumProp/EnumAllProp の型表現
型を文字列 "Number" / "Property" で返すか、数値 0 / 1 で返すか（仕様 6.3.1.12 参照）。

6. ReadAllTemperatures のセンサー名
物理センサー名と識別子（"Sensor1" 等）を実環境に合わせて定義する必要があります。

7. SaveActiveCoordSystem の永続性
現在はメモリ内のみ。プロセス再起動後もファイルに保存するかどうか。

8. Scanning の no-op 方針
現在は全て 0501 を返す。一部のスキャンコマンドについてシミュレートされたダミーデータ（架空の測定点）を返すかどうか。

9. LockAxis / LockPosition の強制
フラグを立てた後、GoTo / PtMeas がエラー 0532 を返すか無視するかを決める必要があります（現在はフラグ保存のみ）。

10. onPtMeasSelfCenter のミューテックス再入問題
onPtMeasSelfCenter と onPtMeasSelfCenterLocked の両方が onPtMeas を直接呼び出しており、同じ stateMu_ を二重取得しようとする可能性があります。std::recursive_mutex への変更か、ロック取得前に処理を分離するリファクタリングが必要です。