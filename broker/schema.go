package main

import (
	"bytes"
	"encoding/base64"
	"errors"
	"image/png"
	"io"
	"regexp"
	"strings"
)

type submissionBody struct {
	Operation string         `json:"operation"`
	Endpoint  string         `json:"endpoint"`
	Input     map[string]any `json:"input"`
	Images    []string       `json:"images"`
	blobs     [][]byte
}

var maximum = map[string]int{"pixverse/v6/text-to-video": 0, "pixverse/v6/image-to-video": 2,
	"wan/v2.7/text-to-video": 0, "wan/v2.7/reference-to-video": 5, "higgsfield-ai/soul/v2/standard": 0}
var aspectRatios = map[string]bool{"16:9": true, "9:16": true, "1:1": true, "4:3": true, "21:9": true}
var identity = regexp.MustCompile(`^[a-f0-9]{8}-[a-f0-9]{4}-[a-f0-9]{4}-[a-f0-9]{4}-[a-f0-9]{12}$`)
var invalid = errors.New("unsupported input")

func validRoute(order *submissionBody) bool {
	cap, allowed := maximum[order.Endpoint]
	if !allowed || len(order.Images) > cap {
		return false
	}
	return cap == 0 || len(order.Images) != 0
}
func validPrompt(input map[string]any) bool {
	prompt, _ := input["prompt"].(string)
	text := strings.TrimSpace(prompt)
	return text != "" && len([]rune(text)) <= 3500
}
func permitted(key string, v any) bool {
	switch key {
	case "prompt":
		return true
	case "resolution":
		return v == "720p"
	case "aspect_ratio":
		ratio, ok := v.(string)
		return ok && aspectRatios[ratio]
	case "prompt_extend", "generate_audio":
		_, ok := v.(bool)
		return ok
	case "duration":
		return integerIn(v, 1, 15)
	case "seed":
		return integerIn(v, 0, 2147483647)
	}
	return false
}
func integerIn(v any, lo, hi int) bool {
	n, ok := v.(float64)
	return ok && float64(int(n)) == n && int(n) >= lo && int(n) <= hi
}
func validArguments(input map[string]any) bool {
	for k, v := range input {
		if !permitted(k, v) {
			return false
		}
	}
	return validPrompt(input)
}
func decode(reader io.Reader) (*submissionBody, error) {
	var order submissionBody
	if err := readOne(reader, &order); err != nil {
		return nil, err
	}
	if !identity.MatchString(order.Operation) || !validRoute(&order) || !validArguments(order.Input) {
		return nil, invalid
	}
	for _, encoded := range order.Images {
		blob, err := approvedImage(encoded)
		if err != nil {
			return nil, err
		}
		order.blobs = append(order.blobs, blob)
	}
	return &order, nil
}
func approvedImage(encoded string) ([]byte, error) {
	data, err := base64.StdEncoding.Strict().DecodeString(encoded)
	if err != nil || len(data) > 8<<20 {
		return nil, invalid
	}
	config, err := png.DecodeConfig(bytes.NewReader(data))
	if err != nil || config.Width > 2048 || config.Height > 2048 {
		return nil, invalid
	}
	return data, nil
}
